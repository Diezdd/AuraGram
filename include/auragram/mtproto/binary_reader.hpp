#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace auragram::mtproto {

class BinaryReader {
public:
    explicit BinaryReader(std::vector<uint8_t> data)
        : buffer_(std::move(data)), offset_(0) {}

    int32_t read_int32() {
        if (buffer_.size() - offset_ < sizeof(int32_t)) {
            throw std::out_of_range("BinaryReader: out of bounds reading int32");
        }
        int32_t value = 0;
        std::memcpy(&value, buffer_.data() + offset_, sizeof(int32_t));
        offset_ += sizeof(int32_t);
        return value;
    }

    uint32_t read_uint32() {
        return static_cast<uint32_t>(read_int32());
    }

    uint32_t peek_uint32() const {
        if (buffer_.size() - offset_ < sizeof(uint32_t)) {
            throw std::out_of_range("BinaryReader: out of bounds peeking uint32");
        }
        uint32_t value = 0;
        std::memcpy(&value, buffer_.data() + offset_, sizeof(uint32_t));
        return value;
    }

    int64_t read_int64() {
        if (buffer_.size() - offset_ < sizeof(int64_t)) {
            throw std::out_of_range("BinaryReader: out of bounds reading int64");
        }
        int64_t value = 0;
        std::memcpy(&value, buffer_.data() + offset_, sizeof(int64_t));
        offset_ += sizeof(int64_t);
        return value;
    }

    uint64_t read_uint64() {
        return static_cast<uint64_t>(read_int64());
    }

    double read_double() {
        if (buffer_.size() - offset_ < sizeof(double)) {
            throw std::out_of_range("BinaryReader: out of bounds reading double");
        }
        double value = 0.0;
        std::memcpy(&value, buffer_.data() + offset_, sizeof(double));
        offset_ += sizeof(double);
        return value;
    }

    bool read_bool() {
        uint32_t ctor = read_uint32();
        if (ctor == 0x997275b5U) {
            return true;
        }
        if (ctor == 0xbc799737U) {
            return false;
        }
        throw std::runtime_error("BinaryReader: invalid Bool constructor ID");
    }

    std::vector<uint8_t> read_bytes() {
        if (offset_ >= buffer_.size()) {
            throw std::out_of_range("BinaryReader: out of bounds reading bytes length");
        }

        size_t length = buffer_[offset_];
        size_t padding = 0;

        if (length < 254) {
            offset_ += 1;
            padding = (length + 1) % 4;
        } else if (length == 254) {
            if (buffer_.size() - offset_ < 4) {
                throw std::out_of_range("BinaryReader: out of bounds reading 254 length");
            }
            length = static_cast<size_t>(buffer_[offset_ + 1]) |
                     (static_cast<size_t>(buffer_[offset_ + 2]) << 8) |
                     (static_cast<size_t>(buffer_[offset_ + 3]) << 16);
            offset_ += 4;
            padding = (length + 4) % 4;
        } else {
            throw std::runtime_error("BinaryReader: invalid length prefix (255)");
        }

        if (length > buffer_.size() - offset_) {
            throw std::out_of_range("BinaryReader: out of bounds reading bytes data");
        }

        std::vector<uint8_t> data(buffer_.begin() + static_cast<std::ptrdiff_t>(offset_),
                                  buffer_.begin() + static_cast<std::ptrdiff_t>(offset_ + length));
        offset_ += length;

        if (padding > 0) {
            padding = 4 - padding;
            if (padding > buffer_.size() - offset_) {
                throw std::out_of_range("BinaryReader: out of bounds reading bytes padding");
            }
            offset_ += padding;
        }

        return data;
    }

    std::string read_string() {
        auto bytes = read_bytes();
        return std::string(bytes.begin(), bytes.end());
    }

    std::vector<uint8_t> read_raw(size_t length) {
        if (length > buffer_.size() - offset_) {
            throw std::out_of_range("BinaryReader: out of bounds reading raw bytes");
        }
        std::vector<uint8_t> data(buffer_.begin() + static_cast<std::ptrdiff_t>(offset_),
                                  buffer_.begin() + static_cast<std::ptrdiff_t>(offset_ + length));
        offset_ += length;
        return data;
    }

    template <size_t N>
    std::array<uint8_t, N> read_fixed() {
        if (N > buffer_.size() - offset_) {
            throw std::out_of_range("BinaryReader: out of bounds reading fixed array");
        }
        std::array<uint8_t, N> out{};
        std::memcpy(out.data(), buffer_.data() + offset_, N);
        offset_ += N;
        return out;
    }

    std::vector<uint8_t> read_bytes_remaining() {
        return read_raw(remaining());
    }

    size_t tell() const { return offset_; }
    size_t size() const { return buffer_.size(); }
    size_t remaining() const { return buffer_.size() - offset_; }
    bool eof() const { return offset_ >= buffer_.size(); }

    void seek(size_t pos) {
        if (pos > buffer_.size()) {
            throw std::out_of_range("BinaryReader::seek out of range");
        }
        offset_ = pos;
    }

    const uint8_t* data() const { return buffer_.data(); }

private:
    std::vector<uint8_t> buffer_;
    size_t offset_;
};

} // namespace auragram::mtproto
