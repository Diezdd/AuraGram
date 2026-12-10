#include "auragram/media/file_manager.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <vector>

#include "auragram/client.hpp"
#include "auragram/crypto/crypto.hpp"
#include "auragram/mtproto/binary_reader.hpp"
#include "auragram/mtproto/binary_writer.hpp"

namespace auragram::media {

namespace {

boost::asio::awaitable<void> send_upload_part(
    TelegramClient& client,
    int64_t file_id,
    int32_t part,
    int32_t total_parts,
    bool is_big,
    const std::vector<uint8_t>& chunk) {
    mtproto::BinaryWriter w;
    if (is_big) {
        api::upload_saveBigFilePart req;
        req.file_id = file_id;
        req.file_part = part;
        req.file_total_parts = total_parts;
        req.bytes = chunk;
        req.serialize(w);
    } else {
        api::upload_saveFilePart req;
        req.file_id = file_id;
        req.file_part = part;
        req.bytes = chunk;
        req.serialize(w);
    }

    auto resp = co_await client.invoke(client.wrap_query(w.release_buffer()));
    mtproto::BinaryReader rr(std::move(resp));
    if (!rr.read_bool()) {
        throw std::runtime_error("Server rejected file upload part (boolFalse)");
    }
}

std::shared_ptr<api::IInputFile> make_input_file(
    int64_t file_id,
    int32_t total_parts,
    bool is_big,
    const std::string& name,
    crypto::Md5Digest& md5) {
    if (is_big) {
        auto input_file = std::make_shared<api::inputFileBig>();
        input_file->id = file_id;
        input_file->parts = total_parts;
        input_file->name = name;
        return input_file;
    }
    auto input_file = std::make_shared<api::inputFile>();
    input_file->id = file_id;
    input_file->parts = total_parts;
    input_file->name = name;
    input_file->md5_checksum = md5.final_hex();
    return input_file;
}

} // namespace

boost::asio::awaitable<std::shared_ptr<api::IInputFile>> FileManager::upload_file(
    const std::string& path,
    ProgressCallback on_progress) {
    std::filesystem::path p(path);
    if (!std::filesystem::exists(p)) {
        throw std::runtime_error("File not found: " + path);
    }

    const uintmax_t file_size = std::filesystem::file_size(p);
    if (file_size == 0) {
        throw std::runtime_error("Cannot upload empty file: " + path);
    }

    constexpr uintmax_t kBigThreshold = 10ULL * 1024 * 1024;
    constexpr int32_t kChunkSize = 512 * 1024;
    const bool is_big = file_size > kBigThreshold;
    const int32_t total_parts = static_cast<int32_t>((file_size + kChunkSize - 1) / kChunkSize);
    const int64_t file_id = static_cast<int64_t>(crypto::random_uint64());

    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Failed to open file: " + path);
    }

    crypto::Md5Digest md5;
    std::vector<uint8_t> buffer(kChunkSize);

    for (int32_t part = 0; part < total_parts; ++part) {
        file.read(reinterpret_cast<char*>(buffer.data()), kChunkSize);
        const std::streamsize gcount = file.gcount();
        if (gcount <= 0) {
            break;
        }
        const size_t bytes_read = static_cast<size_t>(gcount);
        buffer.resize(bytes_read);

        if (!is_big) {
            md5.update(buffer.data(), bytes_read);
        }

        mtproto::BinaryWriter w;
        if (is_big) {
            api::upload_saveBigFilePart req;
            req.file_id = file_id;
            req.file_part = part;
            req.file_total_parts = total_parts;
            req.bytes = buffer;
            req.serialize(w);
        } else {
            api::upload_saveFilePart req;
            req.file_id = file_id;
            req.file_part = part;
            req.bytes = buffer;
            req.serialize(w);
        }

        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        mtproto::BinaryReader rr(std::move(resp));
        if (!rr.read_bool()) {
            throw std::runtime_error("Server rejected file upload part (boolFalse)");
        }
        co_await send_upload_part(client_, file_id, part, total_parts, is_big, buffer);
        if (on_progress) {
            int64_t done = std::min<int64_t>(static_cast<int64_t>(file_size), static_cast<int64_t>(part + 1) * kChunkSize);
            on_progress(done, static_cast<int64_t>(file_size));
        }
        buffer.resize(kChunkSize);
    }

    if (file.bad()) {
        throw std::runtime_error("I/O error while reading file: " + path);
    }

    const std::string name = p.filename().string();
    co_return make_input_file(file_id, total_parts, is_big, name, md5);
}

boost::asio::awaitable<std::shared_ptr<api::IInputFile>> FileManager::upload_bytes(
    std::span<const uint8_t> bytes,
    const std::string& filename,
    ProgressCallback on_progress) {
    if (bytes.empty()) {
        throw std::runtime_error("Cannot upload empty buffer: " + filename);
    }

    constexpr size_t kBigThreshold = 10ULL * 1024 * 1024;
    constexpr size_t kChunkSize = 512 * 1024;
    const bool is_big = bytes.size() > kBigThreshold;
    const int32_t total_parts = static_cast<int32_t>((bytes.size() + kChunkSize - 1) / kChunkSize);
    const int64_t file_id = static_cast<int64_t>(crypto::random_uint64());

    crypto::Md5Digest md5;
    std::vector<uint8_t> chunk;
    chunk.reserve(kChunkSize);

    for (int32_t part = 0; part < total_parts; ++part) {
        const size_t offset = static_cast<size_t>(part) * kChunkSize;
        const size_t len = std::min(kChunkSize, bytes.size() - offset);
        chunk.assign(bytes.begin() + offset, bytes.begin() + offset + len);
        if (!is_big) {
            md5.update(chunk.data(), len);
        }
        co_await send_upload_part(client_, file_id, part, total_parts, is_big, chunk);
        if (on_progress) {
            on_progress(static_cast<int64_t>(offset + len), static_cast<int64_t>(bytes.size()));
        }
    }

    const std::string name = filename.empty() ? "file.bin" : std::filesystem::path(filename).filename().string();
    co_return make_input_file(file_id, total_parts, is_big, name, md5);
}

namespace {

template <typename SinkFn>
boost::asio::awaitable<void> download_chunks(
    TelegramClient& client,
    std::shared_ptr<api::IInputFileLocation> loc,
    SinkFn&& sink,
    ProgressCallback on_progress) {
    if (!loc) {
        throw std::invalid_argument("download: location must not be null");
    }
    constexpr int32_t kLimit = 512 * 1024;
    int64_t offset = 0;
    int target_dc = 0;

    while (true) {
        api::upload_getFile req;
        req.precise = true;
        req.cdn_supported = false;
        req.location = loc;
        req.offset = offset;
        req.limit = kLimit;

        mtproto::BinaryWriter w;
        req.serialize(w);
        auto raw_req = w.release_buffer();

        std::vector<uint8_t> resp;
        bool got_chunk = false;
        for (int migrate_hop = 0; migrate_hop < 5; ++migrate_hop) {
            std::optional<int> migrate_dc;
            try {
                if (target_dc == 0) {
                    resp = co_await client.invoke(client.wrap_query(raw_req));
                } else {
                    resp = co_await client.invoke_on_dc(target_dc, raw_req);
                }
                got_chunk = true;
                break;
            } catch (const RpcException& e) {
                if (auto dc = e.file_migrate_dc()) {
                    migrate_dc = *dc;
                } else {
                    throw;
                }
            }
            if (migrate_dc) {
                target_dc = *migrate_dc;
            }
        }
        if (!got_chunk) {
            throw std::runtime_error("Exceeded maximum FILE_MIGRATE hops");
        }

        mtproto::BinaryReader r(std::move(resp));
        auto obj = api::ITLObject::deserialize(r);

        if (auto f = std::dynamic_pointer_cast<api::upload_file>(obj)) {
            if (f->bytes.empty()) break;
            sink(f->bytes);
            offset += static_cast<int64_t>(f->bytes.size());
            if (on_progress) on_progress(offset, 0);
            if ((offset % 4096) != 0) break;
        } else if (auto cdn = std::dynamic_pointer_cast<api::upload_fileCdnRedirect>(obj)) {
            throw std::runtime_error("CDN file download redirect not supported (dc " +
                                     std::to_string(cdn->dc_id) + ")");
        } else {
            throw std::runtime_error("Unexpected response constructor in upload.getFile");
        }
    }
}

} // namespace

boost::asio::awaitable<void> FileManager::download_file(
    std::shared_ptr<api::IInputFileLocation> loc,
    const std::string& dest_path,
    ProgressCallback on_progress) {
    std::ofstream file(dest_path, std::ios::binary | std::ios::trunc);
    if (!file) {
        throw std::runtime_error("Failed to open destination file: " + dest_path);
    }

    co_await download_chunks(
        client_,
        std::move(loc),
        [&](const std::vector<uint8_t>& bytes) {
            file.write(reinterpret_cast<const char*>(bytes.data()),
                       static_cast<std::streamsize>(bytes.size()));
            if (!file) {
                throw std::runtime_error("Failed while writing downloaded chunk to: " + dest_path);
            }
        },
        std::move(on_progress));

    file.flush();
    if (!file) {
        throw std::runtime_error("Failed to flush downloaded file: " + dest_path);
    }
}

boost::asio::awaitable<std::vector<uint8_t>> FileManager::download_to_bytes(
    std::shared_ptr<api::IInputFileLocation> loc,
    ProgressCallback on_progress) {
    std::vector<uint8_t> out;
    co_await download_chunks(
        client_,
        std::move(loc),
        [&](const std::vector<uint8_t>& bytes) {
            out.insert(out.end(), bytes.begin(), bytes.end());
        },
        std::move(on_progress));
    co_return out;
}

} // namespace auragram::media
