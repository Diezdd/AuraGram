#include "auragram/auth/srp.hpp"
#include <openssl/bn.h>
#include <openssl/sha.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdexcept>
#include <cstring>
#include <initializer_list>
#include <memory>

namespace auragram {
namespace auth {

namespace {

template <typename... Args>
std::vector<uint8_t> sha256_concat(const Args&... args) {
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) throw std::runtime_error("EVP_MD_CTX_new failed");
    EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
    
    auto update = [&](std::span<const uint8_t> s) {
        EVP_DigestUpdate(ctx, s.data(), s.size());
    };
    (update(args), ...);
    
    std::vector<uint8_t> hash(EVP_MD_size(EVP_sha256()));
    EVP_DigestFinal_ex(ctx, hash.data(), nullptr);
    EVP_MD_CTX_free(ctx);
    return hash;
}

std::vector<uint8_t> hash_sha256(std::span<const uint8_t> data, std::span<const uint8_t> salt) {
    return sha256_concat(salt, data, salt);
}

std::vector<uint8_t> calc_password_hash(const std::string& password, std::span<const uint8_t> salt1, std::span<const uint8_t> salt2) {
    std::vector<uint8_t> pass_bytes(password.begin(), password.end());
    auto buf = hash_sha256(pass_bytes, salt1);
    buf = hash_sha256(buf, salt2);

    std::vector<uint8_t> hash(64);
    if (!PKCS5_PBKDF2_HMAC(reinterpret_cast<const char*>(buf.data()), buf.size(),
                           salt1.data(), salt1.size(), 100000,
                           EVP_sha512(), hash.size(), hash.data())) {
        throw std::runtime_error("PBKDF2 failed");
    }

    return hash_sha256(hash, salt2);
}

struct BN_deleter {
    void operator()(BIGNUM* bn) const { if (bn) BN_free(bn); }
};
using BN_ptr = std::unique_ptr<BIGNUM, BN_deleter>;

struct BN_CTX_deleter {
    void operator()(BN_CTX* ctx) const { if (ctx) BN_CTX_free(ctx); }
};
using BN_CTX_ptr = std::unique_ptr<BN_CTX, BN_CTX_deleter>;

std::vector<uint8_t> bn2binpad(const BIGNUM* bn, int pad_len) {
    std::vector<uint8_t> res(pad_len);
    if (BN_bn2binpad(bn, res.data(), pad_len) == -1) {
        throw std::runtime_error("BN_bn2binpad failed");
    }
    return res;
}

} // namespace

SrpResult SrpCalculator::calculate(const SrpInput& input, const std::string& password) {
    BN_CTX_ptr ctx(BN_CTX_new());
    if (!ctx) throw std::runtime_error("BN_CTX_new failed");

    if (input.algo.g <= 1) {
        throw std::invalid_argument("Invalid SRP generator g <= 1");
    }
    if (input.algo.p.size() != 256) {
        throw std::invalid_argument("Invalid SRP prime p length (expected 256 bytes)");
    }
    if (input.srp_B.empty() || input.srp_B.size() > 256) {
        throw std::invalid_argument("Invalid SRP B length");
    }

    auto x = calc_password_hash(password, input.algo.salt1, input.algo.salt2);
    BN_ptr x_bn(BN_bin2bn(x.data(), static_cast<int>(x.size()), nullptr));

    BN_ptr p_bn(BN_bin2bn(input.algo.p.data(), static_cast<int>(input.algo.p.size()), nullptr));
    if (!p_bn || BN_num_bits(p_bn.get()) != 2048 || BN_check_prime(p_bn.get(), ctx.get(), nullptr) != 1) {
        throw std::invalid_argument("Invalid SRP prime p (must be 2048-bit prime)");
    }

    std::vector<uint8_t> B_padded(input.srp_B);
    if (B_padded.size() < 256) {
        B_padded.insert(B_padded.begin(), 256 - B_padded.size(), 0);
    }
    BN_ptr B_bn(BN_bin2bn(B_padded.data(), static_cast<int>(B_padded.size()), nullptr));

    BN_ptr zero(BN_new());
    BN_zero(zero.get());
    if (!B_bn || BN_cmp(zero.get(), B_bn.get()) >= 0 || BN_cmp(B_bn.get(), p_bn.get()) >= 0) {
        throw std::runtime_error("Invalid B value");
    }

    BN_ptr g_bn(BN_new());
    BN_set_word(g_bn.get(), static_cast<BN_ULONG>(input.algo.g));
    if (BN_cmp(g_bn.get(), p_bn.get()) >= 0) {
        throw std::invalid_argument("Invalid SRP generator g >= p");
    }
    auto g_padded = bn2binpad(g_bn.get(), 256);

    std::vector<uint8_t> a(256);
    if (RAND_bytes(a.data(), static_cast<int>(a.size())) != 1) {
        throw std::runtime_error("RAND_bytes failed");
    }
    BN_ptr a_bn(BN_bin2bn(a.data(), static_cast<int>(a.size()), nullptr));

    BN_ptr A_bn(BN_new());
    BN_mod_exp(A_bn.get(), g_bn.get(), a_bn.get(), p_bn.get(), ctx.get());
    if (BN_is_zero(A_bn.get())) {
        throw std::runtime_error("Degenerate SRP A == 0");
    }
    auto A = bn2binpad(A_bn.get(), 256);

    auto u = sha256_concat(A, B_padded);
    BN_ptr u_bn(BN_bin2bn(u.data(), static_cast<int>(u.size()), nullptr));
    if (!u_bn || BN_is_zero(u_bn.get())) {
        throw std::runtime_error("Degenerate SRP u == 0");
    }

    auto k = sha256_concat(input.algo.p, g_padded);
    BN_ptr k_bn(BN_bin2bn(k.data(), static_cast<int>(k.size()), nullptr));

    BN_ptr v_bn(BN_new());
    BN_mod_exp(v_bn.get(), g_bn.get(), x_bn.get(), p_bn.get(), ctx.get());

    BN_ptr kv_bn(BN_new());
    BN_mod_mul(kv_bn.get(), k_bn.get(), v_bn.get(), p_bn.get(), ctx.get());

    BN_ptr t_bn(BN_new());
    BN_sub(t_bn.get(), B_bn.get(), kv_bn.get());
    if (BN_cmp(t_bn.get(), zero.get()) < 0) {
        BN_add(t_bn.get(), t_bn.get(), p_bn.get());
    }
    if (BN_is_zero(t_bn.get())) {
        throw std::runtime_error("Degenerate SRP B == k*v mod p");
    }
    
    BN_ptr exp_bn(BN_new());
    BN_mul(exp_bn.get(), u_bn.get(), x_bn.get(), ctx.get());
    BN_add(exp_bn.get(), exp_bn.get(), a_bn.get());
    
    BN_ptr S_bn(BN_new());
    BN_mod_exp(S_bn.get(), t_bn.get(), exp_bn.get(), p_bn.get(), ctx.get());
    auto S = bn2binpad(S_bn.get(), 256);
    
    auto K = sha256_concat(S);
    
    auto h1 = sha256_concat(input.algo.p);
    auto h2 = sha256_concat(g_padded);
    for (size_t i = 0; i < h1.size(); ++i) {
        h1[i] ^= h2[i];
    }
    
    auto hash_salt1 = sha256_concat(input.algo.salt1);
    auto hash_salt2 = sha256_concat(input.algo.salt2);
    
    auto M1 = sha256_concat(h1, hash_salt1, hash_salt2, A, B_padded, K);
    
    return { input.srp_id, std::move(A), std::move(M1) };
}

} // namespace auth
} // namespace auragram
