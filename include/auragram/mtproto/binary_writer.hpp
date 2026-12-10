#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace auragram::mtproto {

class BinaryWriter {
public:
    BinaryWriter() = default;
    ~BinaryWriter() = default;

    void write_int32(int32_t value) {
        const auto* ptr = reinterpret_cast<const uint8_t*>(&value);
        buffer_.insert(buffer_.end(), ptr, ptr + sizeof(int32_t));
    }

    void write_uint32(uint32_t value) {
        const auto* ptr = reinterpret_cast<const uint8_t*>(&value);
        buffer_.insert(buffer_.end(), ptr, ptr + sizeof(uint32_t));
    }

    void write_int64(int64_t value) {
        const auto* ptr = reinterpret_cast<const uint8_t*>(&value);
        buffer_.insert(buffer_.end(), ptr, ptr + sizeof(int64_t));
    }

    void write_uint64(uint64_t value) {
        const auto* ptr = reinterpret_cast<const uint8_t*>(&value);
        buffer_.insert(buffer_.end(), ptr, ptr + sizeof(uint64_t));
    }

    void write_double(double value) {
        const auto* ptr = reinterpret_cast<const uint8_t*>(&value);
        buffer_.insert(buffer_.end(), ptr, ptr + sizeof(double));
    }

    void write_bool(bool value) {
        write_uint32(value ? 0x997275b5U : 0xbc799737U);
    }

    void write_bytes(const uint8_t* data, size_t length) {
        if (length >= (1ULL << 24)) {
            throw std::length_error("BinaryWriter::write_bytes length exceeds 24-bit TL limit");
        }
        size_t padding = 0;
        if (length < 254) {
            buffer_.push_back(static_cast<uint8_t>(length));
            if (length > 0) {
                buffer_.insert(buffer_.end(), data, data + length);
            }
            padding = (length + 1) % 4;
        } else {
            buffer_.push_back(254);
            buffer_.push_back(static_cast<uint8_t>(length & 0xFF));
            buffer_.push_back(static_cast<uint8_t>((length >> 8) & 0xFF));
            buffer_.push_back(static_cast<uint8_t>((length >> 16) & 0xFF));
            if (length > 0) {
                buffer_.insert(buffer_.end(), data, data + length);
            }
            padding = (length + 4) % 4;
        }

        if (padding > 0) {
            padding = 4 - padding;
            buffer_.insert(buffer_.end(), padding, 0);
        }
    }

    void write_bytes(const std::vector<uint8_t>& bytes) {
        write_bytes(bytes.data(), bytes.size());
    }

    void write_string(const std::string& str) {
        write_bytes(reinterpret_cast<const uint8_t*>(str.data()), str.size());
    }

    // Raw unprefixed bytes (e.g. Int128 / Int256 / raw message payloads)
    void write_raw(const uint8_t* data, size_t length) {
        if (length > 0) {
            buffer_.insert(buffer_.end(), data, data + length);
        }
    }

    void write_raw(const std::vector<uint8_t>& bytes) {
        write_raw(bytes.data(), bytes.size());
    }

    template <size_t N>
    void write_fixed(const std::array<uint8_t, N>& bytes) {
        buffer_.insert(buffer_.end(), bytes.begin(), bytes.end());
    }

    size_t size() const { return buffer_.size(); }

    const std::vector<uint8_t>& get_buffer() const {
        return buffer_;
    }

    std::vector<uint8_t> release_buffer() {
        return std::move(buffer_);
    }

private:
    std::vector<uint8_t> buffer_;
};

} // namespace auragram::mtproto
