#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <boost/asio/awaitable.hpp>

#include "auragram/api/types.hpp"

namespace auragram {
class TelegramClient;
}

namespace auragram::media {

using ProgressCallback = std::function<void(int64_t done_bytes, int64_t total_bytes)>;

class FileManager {
public:
    explicit FileManager(TelegramClient& client) : client_(client) {}

    boost::asio::awaitable<std::shared_ptr<api::IInputFile>> upload_file(
        const std::string& path,
        ProgressCallback on_progress = {});
    boost::asio::awaitable<std::shared_ptr<api::IInputFile>> upload_bytes(
        std::span<const uint8_t> bytes,
        const std::string& filename,
        ProgressCallback on_progress = {});

    boost::asio::awaitable<void> download_file(
        std::shared_ptr<api::IInputFileLocation> loc,
        const std::string& dest_path,
        ProgressCallback on_progress = {});

    boost::asio::awaitable<std::vector<uint8_t>> download_to_bytes(
        std::shared_ptr<api::IInputFileLocation> loc,
        ProgressCallback on_progress = {});

private:
    TelegramClient& client_;
};

} // namespace auragram::media
