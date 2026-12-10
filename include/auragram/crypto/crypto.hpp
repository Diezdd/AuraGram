#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace auragram::crypto {

std::vector<uint8_t> sha1(const std::vector<uint8_t>& data);
std::vector<uint8_t> sha256(const std::vector<uint8_t>& data);
std::array<uint8_t, 32> sha256_pair(std::span<const uint8_t> a, std::span<const uint8_t> b);

std::vector<uint8_t> aes_ige_encrypt(const std::vector<uint8_t>& data,
                                     const std::vector<uint8_t>& key,
                                     const std::vector<uint8_t>& iv);

std::vector<uint8_t> aes_ige_decrypt(const std::vector<uint8_t>& data,
                                     const std::vector<uint8_t>& key,
                                     const std::vector<uint8_t>& iv);

std::vector<uint8_t> random_bytes(size_t count);
uint64_t random_uint64();

void factorize(uint64_t pq, uint64_t& p, uint64_t& q);

std::vector<uint8_t> rsa_encrypt(const std::vector<uint8_t>& data,
                                 const std::vector<uint8_t>& n,
                                 const std::vector<uint8_t>& e);

/// Incremental MD5 digest backed by OpenSSL 3 EVP APIs.
class Md5Digest {
public:
    Md5Digest();
    ~Md5Digest();

    Md5Digest(const Md5Digest&) = delete;
    Md5Digest& operator=(const Md5Digest&) = delete;
    Md5Digest(Md5Digest&&) noexcept;
    Md5Digest& operator=(Md5Digest&&) noexcept;

    void update(const uint8_t* data, size_t length);
    void update(const std::vector<uint8_t>& data) { update(data.data(), data.size()); }
    std::string final_hex();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

std::vector<uint8_t> gzip_decompress(const std::vector<uint8_t>& compressed,
                                     size_t max_output_bytes = 64 * 1024 * 1024);

std::vector<uint8_t> pbkdf2_hmac_sha256(const std::vector<uint8_t>& ikm,
                                        const std::vector<uint8_t>& salt,
                                        int iterations = 100000,
                                        size_t out_len = 32);

/// Returns [magic "AG1\x01" (4B) | iv (12B) | tag (16B) | ciphertext].
std::vector<uint8_t> aes_256_gcm_encrypt(const std::vector<uint8_t>& plaintext,
                                         const std::vector<uint8_t>& key,
                                         const std::vector<uint8_t>& aad = {});

/// Returns std::nullopt on invalid format, wrong key, wrong AAD, or tampered data.
std::optional<std::vector<uint8_t>> aes_256_gcm_decrypt(const std::vector<uint8_t>& blob,
                                                        const std::vector<uint8_t>& key,
                                                        const std::vector<uint8_t>& aad = {});

void secure_zero(void* ptr, size_t len);

/// Cross-platform stable machine fingerprint (Windows, Linux, Android, macOS).
std::string machine_fingerprint();

} // namespace auragram::crypto
