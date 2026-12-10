#include <auragram/crypto/crypto.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <stdexcept>

#include <openssl/bn.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <zlib.h>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#elif defined(__ANDROID__)
#  include <sys/system_properties.h>
#  include <unistd.h>
#elif defined(__APPLE__)
#  include <sys/sysctl.h>
#  include <unistd.h>
#elif defined(__linux__)
#  include <sys/utsname.h>
#  include <unistd.h>
#endif

namespace auragram::crypto {

namespace {

using CipherCtxPtr = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;
using MdCtxPtr = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;
using BnPtr = std::unique_ptr<BIGNUM, decltype(&BN_free)>;
using BnCtxPtr = std::unique_ptr<BN_CTX, decltype(&BN_CTX_free)>;

std::vector<uint8_t> evp_digest(const EVP_MD* md, const std::vector<uint8_t>& data) {
    thread_local MdCtxPtr ctx(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
    if (!ctx) {
        throw std::runtime_error("Failed to allocate EVP_MD_CTX");
    }
    EVP_MD_CTX_reset(ctx.get());
    unsigned int out_len = EVP_MD_size(md);
    std::vector<uint8_t> digest(out_len);
    if (EVP_DigestInit_ex(ctx.get(), md, nullptr) != 1 ||
        EVP_DigestUpdate(ctx.get(), data.data(), data.size()) != 1 ||
        EVP_DigestFinal_ex(ctx.get(), digest.data(), &out_len) != 1) {
        throw std::runtime_error("EVP digest computation failed");
    }
    digest.resize(out_len);
    return digest;
}

std::vector<uint8_t> aes_ige_crypt(const std::vector<uint8_t>& data,
                                   const std::vector<uint8_t>& key,
                                   const std::vector<uint8_t>& iv,
                                   bool encrypt) {
    constexpr size_t kBlockSize = 16;
    if (data.size() % kBlockSize != 0) {
        throw std::invalid_argument("Data length must be a multiple of AES block size");
    }
    if (key.size() != 32 || iv.size() != 32) {
        throw std::invalid_argument("Key and IV must be 32 bytes for AES-256 IGE");
    }

    thread_local CipherCtxPtr ctx(EVP_CIPHER_CTX_new(), &EVP_CIPHER_CTX_free);
    if (!ctx) {
        throw std::runtime_error("Failed to allocate EVP_CIPHER_CTX");
    }
    EVP_CIPHER_CTX_reset(ctx.get());

    int init_ok = encrypt
        ? EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_ecb(), nullptr, key.data(), nullptr)
        : EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_ecb(), nullptr, key.data(), nullptr);
    if (init_ok != 1 || EVP_CIPHER_CTX_set_padding(ctx.get(), 0) != 1) {
        throw std::runtime_error("Failed to initialize AES-256 ECB context for IGE");
    }

    std::vector<uint8_t> out(data.size());
    std::array<uint8_t, kBlockSize> prev_cipher{};
    std::array<uint8_t, kBlockSize> prev_plain{};
    std::array<uint8_t, kBlockSize> block{};
    std::memcpy(prev_cipher.data(), iv.data(), kBlockSize);
    std::memcpy(prev_plain.data(), iv.data() + kBlockSize, kBlockSize);

    for (size_t offset = 0; offset < data.size(); offset += kBlockSize) {
        const uint8_t* in_blk = data.data() + offset;
        uint8_t* out_blk = out.data() + offset;
        int out_len = 0;

        if (encrypt) {
            for (size_t j = 0; j < kBlockSize; ++j) {
                block[j] = in_blk[j] ^ prev_cipher[j];
            }
            if (EVP_EncryptUpdate(ctx.get(), out_blk, &out_len, block.data(), kBlockSize) != 1) {
                throw std::runtime_error("AES-256 IGE encrypt step failed");
            }
            for (size_t j = 0; j < kBlockSize; ++j) {
                out_blk[j] ^= prev_plain[j];
            }
            std::memcpy(prev_plain.data(), in_blk, kBlockSize);
            std::memcpy(prev_cipher.data(), out_blk, kBlockSize);
        } else {
            for (size_t j = 0; j < kBlockSize; ++j) {
                block[j] = in_blk[j] ^ prev_plain[j];
            }
            if (EVP_DecryptUpdate(ctx.get(), out_blk, &out_len, block.data(), kBlockSize) != 1) {
                throw std::runtime_error("AES-256 IGE decrypt step failed");
            }
            for (size_t j = 0; j < kBlockSize; ++j) {
                out_blk[j] ^= prev_cipher[j];
            }
            std::memcpy(prev_cipher.data(), in_blk, kBlockSize);
            std::memcpy(prev_plain.data(), out_blk, kBlockSize);
        }
    }

    return out;
}

uint64_t gcd(uint64_t a, uint64_t b) {
    while (b != 0) {
        a %= b;
        std::swap(a, b);
    }
    return a;
}

uint64_t mul_mod64(uint64_t a, uint64_t b, uint64_t mod) {
    return static_cast<uint64_t>((static_cast<unsigned __int128>(a) * b) % mod);
}

uint64_t pow_mod64(uint64_t base, uint64_t exp, uint64_t mod) {
    uint64_t res = 1 % mod;
    base %= mod;
    while (exp > 0) {
        if (exp & 1ULL) res = mul_mod64(res, base, mod);
        base = mul_mod64(base, base, mod);
        exp >>= 1ULL;
    }
    return res;
}

bool is_prime_u64(uint64_t n) {
    if (n < 2) return false;
    for (uint64_t p : {2ULL, 3ULL, 5ULL, 7ULL, 11ULL, 13ULL, 17ULL, 19ULL, 23ULL, 29ULL, 31ULL, 37ULL}) {
        if (n == p) return true;
        if (n % p == 0) return false;
    }
    uint64_t d = n - 1;
    int s = 0;
    while ((d & 1ULL) == 0) {
        d >>= 1ULL;
        ++s;
    }
    // Deterministic bases for all 64-bit unsigned integers
    for (uint64_t a : {2ULL, 325ULL, 9375ULL, 28178ULL, 450775ULL, 9780504ULL, 1795265022ULL}) {
        if (a % n == 0) continue;
        uint64_t x = pow_mod64(a, d, n);
        if (x == 1 || x == n - 1) continue;
        bool composite = true;
        for (int r = 1; r < s; ++r) {
            x = mul_mod64(x, x, n);
            if (x == n - 1) {
                composite = false;
                break;
            }
        }
        if (composite) return false;
    }
    return true;
}

} // namespace

std::vector<uint8_t> sha1(const std::vector<uint8_t>& data) {
    return evp_digest(EVP_sha1(), data);
}

std::vector<uint8_t> sha256(const std::vector<uint8_t>& data) {
    return evp_digest(EVP_sha256(), data);
}

std::array<uint8_t, 32> sha256_pair(std::span<const uint8_t> a, std::span<const uint8_t> b) {
    thread_local MdCtxPtr ctx(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
    if (!ctx) {
        throw std::runtime_error("Failed to allocate EVP_MD_CTX");
    }
    EVP_MD_CTX_reset(ctx.get());
    std::array<uint8_t, 32> out{};
    unsigned int out_len = 32;
    if (EVP_DigestInit_ex(ctx.get(), EVP_sha256(), nullptr) != 1 ||
        (!a.empty() && EVP_DigestUpdate(ctx.get(), a.data(), a.size()) != 1) ||
        (!b.empty() && EVP_DigestUpdate(ctx.get(), b.data(), b.size()) != 1) ||
        EVP_DigestFinal_ex(ctx.get(), out.data(), &out_len) != 1) {
        throw std::runtime_error("EVP sha256_pair computation failed");
    }
    return out;
}

std::vector<uint8_t> aes_ige_encrypt(const std::vector<uint8_t>& data,
                                     const std::vector<uint8_t>& key,
                                     const std::vector<uint8_t>& iv) {
    return aes_ige_crypt(data, key, iv, true);
}

std::vector<uint8_t> aes_ige_decrypt(const std::vector<uint8_t>& data,
                                     const std::vector<uint8_t>& key,
                                     const std::vector<uint8_t>& iv) {
    return aes_ige_crypt(data, key, iv, false);
}

std::vector<uint8_t> random_bytes(size_t count) {
    std::vector<uint8_t> buf(count);
    if (count > 0 && RAND_bytes(buf.data(), static_cast<int>(count)) != 1) {
        throw std::runtime_error("OpenSSL RAND_bytes failed");
    }
    return buf;
}

uint64_t random_uint64() {
    uint64_t val = 0;
    if (RAND_bytes(reinterpret_cast<unsigned char*>(&val), sizeof(val)) != 1) {
        throw std::runtime_error("OpenSSL RAND_bytes failed");
    }
    return val;
}

void factorize(uint64_t pq, uint64_t& p, uint64_t& q) {
    if (pq <= 3 || is_prime_u64(pq)) {
        throw std::invalid_argument("Cannot factorize prime or trivial pq <= 3");
    }
    if (pq % 2 == 0) {
        p = 2;
        q = pq / 2;
        return;
    }

    std::mt19937_64 rng(random_uint64());
    uint64_t x = 2;
    uint64_t y = 2;
    uint64_t d = 1;
    uint64_t c = 1;

    auto f = [pq, &c](uint64_t val) {
        return static_cast<uint64_t>((static_cast<unsigned __int128>(val) * val + c) % pq);
    };

    for (uint64_t iter = 0; iter < 5000000ULL && d == 1; ++iter) {
        x = f(x);
        y = f(f(y));
        uint64_t diff = x > y ? x - y : y - x;
        d = gcd(diff, pq);
        if (d == pq) {
            x = (rng() % (pq - 2)) + 2;
            y = x;
            c = (rng() % (pq - 1)) + 1;
            d = 1;
        }
    }

    if (d <= 1 || d >= pq) {
        throw std::runtime_error("factorize failed to find non-trivial factor");
    }

    p = std::min(d, pq / d);
    q = std::max(d, pq / d);
}

std::vector<uint8_t> rsa_encrypt(const std::vector<uint8_t>& data,
                                 const std::vector<uint8_t>& n,
                                 const std::vector<uint8_t>& e) {
    BnPtr bn_data(BN_bin2bn(data.data(), static_cast<int>(data.size()), nullptr), &BN_free);
    BnPtr bn_n(BN_bin2bn(n.data(), static_cast<int>(n.size()), nullptr), &BN_free);
    BnPtr bn_e(BN_bin2bn(e.data(), static_cast<int>(e.size()), nullptr), &BN_free);
    BnCtxPtr ctx(BN_CTX_new(), &BN_CTX_free);
    BnPtr bn_res(BN_new(), &BN_free);

    if (!bn_data || !bn_n || !bn_e || !ctx || !bn_res) {
        throw std::runtime_error("Failed to allocate OpenSSL BIGNUM for RSA");
    }
    if (BN_mod_exp(bn_res.get(), bn_data.get(), bn_e.get(), bn_n.get(), ctx.get()) != 1) {
        throw std::runtime_error("BN_mod_exp failed in RSA encryption");
    }

    const size_t n_len = n.size();
    const size_t num_bytes = static_cast<size_t>(BN_num_bytes(bn_res.get()));
    if (num_bytes > n_len) {
        throw std::runtime_error("RSA result exceeds modulus size");
    }

    std::vector<uint8_t> result(n_len, 0);
    BN_bn2bin(bn_res.get(), result.data() + (n_len - num_bytes));
    return result;
}

struct Md5Digest::Impl {
    MdCtxPtr ctx{EVP_MD_CTX_new(), &EVP_MD_CTX_free};
    bool finalized = false;
};

Md5Digest::Md5Digest() : impl_(std::make_unique<Impl>()) {
    if (!impl_->ctx || EVP_DigestInit_ex(impl_->ctx.get(), EVP_md5(), nullptr) != 1) {
        throw std::runtime_error("Failed to initialize EVP MD5 digest");
    }
}

Md5Digest::~Md5Digest() = default;
Md5Digest::Md5Digest(Md5Digest&&) noexcept = default;
Md5Digest& Md5Digest::operator=(Md5Digest&&) noexcept = default;

void Md5Digest::update(const uint8_t* data, size_t length) {
    if (!impl_ || !impl_->ctx) {
        throw std::logic_error("Md5Digest::update called on moved-from object");
    }
    if (impl_->finalized) {
        throw std::logic_error("Md5Digest::update called after final_hex");
    }
    if (length > 0 && EVP_DigestUpdate(impl_->ctx.get(), data, length) != 1) {
        throw std::runtime_error("EVP_DigestUpdate failed for MD5");
    }
}

std::string Md5Digest::final_hex() {
    if (!impl_ || !impl_->ctx) {
        throw std::logic_error("Md5Digest::final_hex called on moved-from object");
    }
    if (impl_->finalized) {
        throw std::logic_error("Md5Digest::final_hex called twice");
    }
    impl_->finalized = true;
    unsigned char raw[EVP_MAX_MD_SIZE];
    unsigned int len = 0;
    if (EVP_DigestFinal_ex(impl_->ctx.get(), raw, &len) != 1) {
        throw std::runtime_error("EVP_DigestFinal_ex failed for MD5");
    }
    std::ostringstream ss;
    ss << std::hex << std::setfill('0');
    for (unsigned int i = 0; i < len; ++i) {
        ss << std::setw(2) << static_cast<unsigned int>(raw[i]);
    }
    return ss.str();
}

std::vector<uint8_t> gzip_decompress(const std::vector<uint8_t>& compressed, size_t max_output_bytes) {
    if (compressed.empty()) {
        return {};
    }

    z_stream strm{};
    strm.next_in = const_cast<Bytef*>(compressed.data());
    strm.avail_in = static_cast<uInt>(compressed.size());

    // 16 + MAX_WBITS enables automatic gzip header decoding
    if (inflateInit2(&strm, 16 + MAX_WBITS) != Z_OK) {
        throw std::runtime_error("zlib inflateInit2 failed");
    }

    struct ZStreamGuard {
        z_stream* s;
        ~ZStreamGuard() { inflateEnd(s); }
    } guard{&strm};

    std::vector<uint8_t> out;
    std::array<uint8_t, 32768> chunk{};

    int ret = Z_OK;
    do {
        strm.next_out = chunk.data();
        strm.avail_out = static_cast<uInt>(chunk.size());
        ret = inflate(&strm, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            throw std::runtime_error("zlib inflate failed with code: " + std::to_string(ret));
        }
        size_t have = chunk.size() - strm.avail_out;
        if (out.size() + have > max_output_bytes) {
            throw std::runtime_error("gzip_decompress exceeded safety output limit");
        }
        out.insert(out.end(), chunk.data(), chunk.data() + have);
    } while (ret != Z_STREAM_END);

    return out;
}

std::vector<uint8_t> pbkdf2_hmac_sha256(const std::vector<uint8_t>& ikm,
                                        const std::vector<uint8_t>& salt,
                                        int iterations,
                                        size_t out_len) {
    std::vector<uint8_t> out(out_len);
    if (PKCS5_PBKDF2_HMAC(reinterpret_cast<const char*>(ikm.data()),
                          static_cast<int>(ikm.size()),
                          salt.data(),
                          static_cast<int>(salt.size()),
                          iterations,
                          EVP_sha256(),
                          static_cast<int>(out_len),
                          out.data()) != 1) {
        throw std::runtime_error("PKCS5_PBKDF2_HMAC failed");
    }
    return out;
}

namespace {
constexpr std::array<uint8_t, 4> kGcmMagic = {'A', 'G', '1', 0x01};
constexpr size_t kGcmIvLen = 12;
constexpr size_t kGcmTagLen = 16;
} // namespace

std::vector<uint8_t> aes_256_gcm_encrypt(const std::vector<uint8_t>& plaintext,
                                         const std::vector<uint8_t>& key,
                                         const std::vector<uint8_t>& aad) {
    if (key.size() != 32) {
        throw std::invalid_argument("aes_256_gcm_encrypt requires a 32-byte key");
    }
    auto iv = random_bytes(kGcmIvLen);
    thread_local CipherCtxPtr ctx(EVP_CIPHER_CTX_new(), &EVP_CIPHER_CTX_free);
    if (!ctx) {
        throw std::runtime_error("Failed to allocate EVP_CIPHER_CTX");
    }
    EVP_CIPHER_CTX_reset(ctx.get());
    if (EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1 ||
        EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, static_cast<int>(kGcmIvLen), nullptr) != 1 ||
        EVP_EncryptInit_ex(ctx.get(), nullptr, nullptr, key.data(), iv.data()) != 1) {
        throw std::runtime_error("EVP_EncryptInit_ex failed for AES-256-GCM");
    }
    int len = 0;
    if (!aad.empty()) {
        if (EVP_EncryptUpdate(ctx.get(), nullptr, &len, aad.data(), static_cast<int>(aad.size())) != 1) {
            throw std::runtime_error("EVP_EncryptUpdate AAD failed");
        }
    }
    std::vector<uint8_t> ciphertext(plaintext.size());
    if (!plaintext.empty()) {
        if (EVP_EncryptUpdate(ctx.get(), ciphertext.data(), &len,
                              plaintext.data(), static_cast<int>(plaintext.size())) != 1) {
            throw std::runtime_error("EVP_EncryptUpdate failed");
        }
    }
    int final_len = 0;
    if (EVP_EncryptFinal_ex(ctx.get(), ciphertext.data() + len, &final_len) != 1) {
        throw std::runtime_error("EVP_EncryptFinal_ex failed");
    }
    ciphertext.resize(static_cast<size_t>(len + final_len));

    std::array<uint8_t, kGcmTagLen> tag{};
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, static_cast<int>(kGcmTagLen), tag.data()) != 1) {
        throw std::runtime_error("EVP_CTRL_GCM_GET_TAG failed");
    }

    std::vector<uint8_t> out;
    out.reserve(kGcmMagic.size() + kGcmIvLen + kGcmTagLen + ciphertext.size());
    out.insert(out.end(), kGcmMagic.begin(), kGcmMagic.end());
    out.insert(out.end(), iv.begin(), iv.end());
    out.insert(out.end(), tag.begin(), tag.end());
    out.insert(out.end(), ciphertext.begin(), ciphertext.end());
    return out;
}

std::optional<std::vector<uint8_t>> aes_256_gcm_decrypt(const std::vector<uint8_t>& blob,
                                                        const std::vector<uint8_t>& key,
                                                        const std::vector<uint8_t>& aad) {
    constexpr size_t kHeaderLen = kGcmMagic.size() + kGcmIvLen + kGcmTagLen;
    if (key.size() != 32 || blob.size() < kHeaderLen) {
        return std::nullopt;
    }
    if (!std::equal(kGcmMagic.begin(), kGcmMagic.end(), blob.begin())) {
        return std::nullopt;
    }

    const uint8_t* iv = blob.data() + kGcmMagic.size();
    const uint8_t* tag = iv + kGcmIvLen;
    const uint8_t* ct = tag + kGcmTagLen;
    const size_t ct_len = blob.size() - kHeaderLen;

    CipherCtxPtr ctx(EVP_CIPHER_CTX_new(), &EVP_CIPHER_CTX_free);
    if (!ctx) {
        return std::nullopt;
    }
    if (EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1 ||
        EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, static_cast<int>(kGcmIvLen), nullptr) != 1 ||
        EVP_DecryptInit_ex(ctx.get(), nullptr, nullptr, key.data(), iv) != 1) {
        return std::nullopt;
    }
    int len = 0;
    if (!aad.empty()) {
        if (EVP_DecryptUpdate(ctx.get(), nullptr, &len, aad.data(), static_cast<int>(aad.size())) != 1) {
            return std::nullopt;
        }
    }
    std::vector<uint8_t> plaintext(ct_len);
    if (ct_len > 0) {
        if (EVP_DecryptUpdate(ctx.get(), plaintext.data(), &len, ct, static_cast<int>(ct_len)) != 1) {
            return std::nullopt;
        }
    }
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG,
                            static_cast<int>(kGcmTagLen),
                            const_cast<uint8_t*>(tag)) != 1) {
        return std::nullopt;
    }
    int final_len = 0;
    if (EVP_DecryptFinal_ex(ctx.get(), plaintext.data() + len, &final_len) != 1) {
        secure_zero(plaintext.data(), plaintext.size());
        return std::nullopt;
    }
    plaintext.resize(static_cast<size_t>(len + final_len));
    return plaintext;
}

void secure_zero(void* ptr, size_t len) {
    if (ptr && len > 0) {
        OPENSSL_cleanse(ptr, len);
    }
}

std::string machine_fingerprint() {
    std::string raw;

#if defined(_WIN32)
    char guid[256]{};
    DWORD guid_len = sizeof(guid);
    if (RegGetValueA(HKEY_LOCAL_MACHINE,
                     "SOFTWARE\\Microsoft\\Cryptography",
                     "MachineGuid",
                     RRF_RT_REG_SZ,
                     nullptr,
                     guid,
                     &guid_len) == ERROR_SUCCESS) {
        raw += guid;
    }
    char comp[256]{};
    DWORD comp_len = sizeof(comp);
    if (GetComputerNameA(comp, &comp_len)) {
        raw += "|";
        raw += comp;
    }
#elif defined(__ANDROID__)
    auto read_prop = [](const char* name) -> std::string {
        char val[PROP_VALUE_MAX]{};
        int n = __system_property_get(name, val);
        return (n > 0) ? std::string(val, static_cast<size_t>(n)) : std::string();
    };
    raw += read_prop("ro.boot.serialno");
    raw += "|";
    raw += read_prop("ro.serialno");
    raw += "|";
    raw += read_prop("ro.build.fingerprint");
    raw += "|";
    raw += read_prop("ro.product.model");
#elif defined(__APPLE__)
    char uuid[128]{};
    size_t ulen = sizeof(uuid);
    if (sysctlbyname("kern.uuid", uuid, &ulen, nullptr, 0) == 0 && ulen > 0) {
        raw.assign(uuid, ulen > 0 && uuid[ulen - 1] == '\0' ? ulen - 1 : ulen);
    }
    char host[256]{};
    if (gethostname(host, sizeof(host)) == 0) {
        raw += "|";
        raw += host;
    }
#elif defined(__linux__)
    auto read_first_line = [](const char* path) -> std::string {
        std::ifstream f(path);
        std::string line;
        if (f && std::getline(f, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) {
                line.pop_back();
            }
            return line;
        }
        return {};
    };
    std::string mid = read_first_line("/etc/machine-id");
    if (mid.empty()) {
        mid = read_first_line("/var/lib/dbus/machine-id");
    }
    raw += mid;
    struct utsname uts{};
    if (uname(&uts) == 0) {
        raw += "|";
        raw += uts.nodename;
        raw += "|";
        raw += uts.machine;
    }
#endif

    if (raw.empty()) {
        raw = "fallback-generic-host";
    }
    const std::string tagged = "AuraGram-Machine-v1:" + raw;
    auto digest = sha256(std::vector<uint8_t>(tagged.begin(), tagged.end()));
    std::ostringstream ss;
    ss << std::hex << std::setfill('0');
    for (uint8_t b : digest) {
        ss << std::setw(2) << static_cast<unsigned int>(b);
    }
    return ss.str();
}

} // namespace auragram::crypto
