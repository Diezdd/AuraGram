#pragma once

#include "auragram/crypto/crypto.hpp"
#include "auragram/mtproto/binary_reader.hpp"
#include "auragram/mtproto/binary_writer.hpp"
#include "auragram/mtproto/mtproto_types.hpp"
#include "auragram/net/tcp_transport.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <boost/asio/awaitable.hpp>
#include <openssl/bn.h>

namespace auragram::auth {

using auragram::mtproto::BinaryReader;
using auragram::mtproto::BinaryWriter;
using boost::asio::awaitable;

struct AuthKeyResult {
    std::vector<uint8_t> auth_key;
    uint64_t server_salt = 0;
    int64_t time_offset = 0;
};

struct RsaPublicKeyEntry {
    uint64_t fingerprint = 0;
    bool is_old = false;
    std::vector<uint8_t> n;
    std::vector<uint8_t> e;
};

class AuthKeyExchange {
public:
    explicit AuthKeyExchange(net::TcpTransport& transport, int32_t dc_id = 2)
        : transport_(transport), dc_id_(dc_id) {
        init_default_rsa_keys();
    }

    void add_rsa_key(uint64_t fingerprint, std::vector<uint8_t> n, std::vector<uint8_t> e, bool is_old = false) {
        rsa_keys_.push_back(RsaPublicKeyEntry{fingerprint, is_old, std::move(n), std::move(e)});
    }

    static std::pair<uint64_t, uint64_t> factorize_pq(uint64_t pq) {
        uint64_t p = 0;
        uint64_t q = 0;
        crypto::factorize(pq, p, q);
        return {p, q};
    }

    awaitable<AuthKeyResult> execute(std::optional<int32_t> temp_expires_in = std::nullopt) {
        // Step 1: req_pq_multi
        const auto nonce_vec = crypto::random_bytes(16);
        std::array<uint8_t, 16> nonce{};
        std::memcpy(nonce.data(), nonce_vec.data(), 16);

        mtproto::tl::req_pq_multi req_pq;
        req_pq.nonce = nonce;
        BinaryWriter req_pq_w;
        req_pq.serialize(req_pq_w);
        co_await transport_.send(wrap_unencrypted(req_pq_w.release_buffer()));

        auto pq_resp = unwrap_unencrypted(co_await transport_.receive());
        BinaryReader pq_reader(pq_resp);
        auto res_pq = mtproto::tl::resPQ::deserialize(pq_reader);

        if (res_pq->nonce != nonce) {
            throw std::runtime_error("AuthKeyExchange: resPQ nonce mismatch");
        }

        const auto& server_nonce = res_pq->server_nonce;
        const std::vector<uint8_t> pq_bytes(res_pq->pq.begin(), res_pq->pq.end());
        if (pq_bytes.empty() || pq_bytes.size() > 8) {
            throw std::runtime_error("AuthKeyExchange: invalid pq byte length");
        }

        // Step 2: Factorize pq
        uint64_t pq_val = 0;
        for (uint8_t byte : pq_bytes) {
            pq_val = (pq_val << 8) | byte;
        }
        auto [p_val, q_val] = factorize_pq(pq_val);
        std::vector<uint8_t> p_bytes = to_bytes(p_val);
        std::vector<uint8_t> q_bytes = to_bytes(q_val);

        // Step 3: Select RSA key matching server fingerprints (prefer current keys over old fallback keys)
        const RsaPublicKeyEntry* selected_key = select_rsa_key(res_pq->server_public_key_fingerprints);
        if (!selected_key) {
            throw std::runtime_error("AuthKeyExchange: no matching Telegram RSA public key fingerprint found");
        }

        const auto new_nonce_vec = crypto::random_bytes(32);
        std::array<uint8_t, 32> new_nonce{};
        std::memcpy(new_nonce.data(), new_nonce_vec.data(), 32);

        mtproto::tl::p_q_inner_data_dc inner_dc;
        inner_dc.pq = std::string(pq_bytes.begin(), pq_bytes.end());
        inner_dc.p = std::string(p_bytes.begin(), p_bytes.end());
        inner_dc.q = std::string(q_bytes.begin(), q_bytes.end());
        inner_dc.nonce = nonce;
        inner_dc.server_nonce = server_nonce;
        inner_dc.new_nonce = new_nonce;
        inner_dc.dc = dc_id_;

        BinaryWriter inner_w;
        if (temp_expires_in.has_value()) {
            inner_w.write_uint32(0x56fddf88U); // p_q_inner_data_temp_dc
            inner_w.write_string(inner_dc.pq);
            inner_w.write_string(inner_dc.p);
            inner_w.write_string(inner_dc.q);
            inner_w.write_fixed<16>(inner_dc.nonce);
            inner_w.write_fixed<16>(inner_dc.server_nonce);
            inner_w.write_fixed<32>(inner_dc.new_nonce);
            inner_w.write_int32(inner_dc.dc);
            inner_w.write_int32(*temp_expires_in);
        } else {
            inner_dc.serialize(inner_w);
        }
        std::vector<uint8_t> rsa_padded = mtproto_rsa_pad(inner_w.release_buffer(), selected_key->n.size());
        std::vector<uint8_t> encrypted_data = crypto::rsa_encrypt(rsa_padded, selected_key->n, selected_key->e);

        mtproto::tl::req_DH_params req_dh;
        req_dh.nonce = nonce;
        req_dh.server_nonce = server_nonce;
        req_dh.p = inner_dc.p;
        req_dh.q = inner_dc.q;
        req_dh.public_key_fingerprint = static_cast<int64_t>(selected_key->fingerprint);
        req_dh.encrypted_data = std::string(encrypted_data.begin(), encrypted_data.end());

        BinaryWriter req_dh_w;
        req_dh.serialize(req_dh_w);
        co_await transport_.send(wrap_unencrypted(req_dh_w.release_buffer()));

        auto dh_resp = unwrap_unencrypted(co_await transport_.receive());
        BinaryReader dh_reader(dh_resp);
        uint32_t dh_ctor = dh_reader.read_uint32();
        if (dh_ctor == 0x79cb045dU) { // server_DH_params_fail
            throw std::runtime_error("AuthKeyExchange: server_DH_params_fail received");
        }
        if (dh_ctor != mtproto::tl::server_DH_params_ok::ID) {
            std::ostringstream ss;
            ss << "AuthKeyExchange: unexpected req_DH_params constructor 0x" << std::hex << dh_ctor;
            throw std::runtime_error(ss.str());
        }

        mtproto::tl::server_DH_params_ok server_dh;
        server_dh.deserialize_body(dh_reader);
        if (server_dh.nonce != nonce || server_dh.server_nonce != server_nonce) {
            throw std::runtime_error("AuthKeyExchange: server_DH_params_ok nonce mismatch");
        }

        std::vector<uint8_t> server_nonce_vec(server_nonce.begin(), server_nonce.end());
        auto [aes_key, aes_iv] = compute_aes_key_iv(server_nonce_vec, new_nonce_vec);

        std::vector<uint8_t> enc_answer(server_dh.encrypted_answer.begin(), server_dh.encrypted_answer.end());
        if (enc_answer.size() < 32 || (enc_answer.size() % 16) != 0) {
            throw std::runtime_error("AuthKeyExchange: invalid encrypted_answer block size");
        }
        std::vector<uint8_t> dh_inner_dec = crypto::aes_ige_decrypt(enc_answer, aes_key, aes_iv);
        if (dh_inner_dec.size() <= 20) {
            throw std::runtime_error("AuthKeyExchange: decrypted DH answer too short");
        }

        std::vector<uint8_t> answer_hash(dh_inner_dec.begin(), dh_inner_dec.begin() + 20);
        std::vector<uint8_t> inner_payload(dh_inner_dec.begin() + 20, dh_inner_dec.end());

        BinaryReader inner_reader(inner_payload);
        auto inner = mtproto::tl::server_DH_inner_data::deserialize(inner_reader);
        const size_t exact_inner_len = inner_reader.tell();
        std::vector<uint8_t> exact_inner_bytes(inner_payload.begin(),
                                               inner_payload.begin() + static_cast<std::ptrdiff_t>(exact_inner_len));
        if (crypto::sha1(exact_inner_bytes) != answer_hash) {
            throw std::runtime_error("AuthKeyExchange: server_DH_inner_data SHA-1 integrity mismatch");
        }
        if (inner->nonce != nonce || inner->server_nonce != server_nonce) {
            throw std::runtime_error("AuthKeyExchange: server_DH_inner_data nonce mismatch");
        }

        const std::vector<uint8_t> dh_prime(inner->dh_prime.begin(), inner->dh_prime.end());
        const std::vector<uint8_t> g_a(inner->g_a.begin(), inner->g_a.end());
        const int32_t g_val = inner->g;
        const int32_t server_time = inner->server_time;

        // Compute g_b = g^b mod dh_prime and auth_key = g_a^b mod dh_prime with MTProto DH safety checks
        const std::vector<uint8_t> b = crypto::random_bytes(256);

        using BnPtr = std::unique_ptr<BIGNUM, decltype(&BN_free)>;
        using BnCtxPtr = std::unique_ptr<BN_CTX, decltype(&BN_CTX_free)>;

        BnPtr bn_b(BN_bin2bn(b.data(), static_cast<int>(b.size()), nullptr), &BN_free);
        BnPtr bn_dh_prime(BN_bin2bn(dh_prime.data(), static_cast<int>(dh_prime.size()), nullptr), &BN_free);
        BnPtr bn_g_a(BN_bin2bn(g_a.data(), static_cast<int>(g_a.size()), nullptr), &BN_free);
        BnPtr bn_g(BN_new(), &BN_free);
        BnPtr bn_one(BN_new(), &BN_free);
        BnPtr bn_p_minus_1(BN_new(), &BN_free);
        BnCtxPtr ctx(BN_CTX_new(), &BN_CTX_free);
        BnPtr bn_g_b(BN_new(), &BN_free);
        BnPtr bn_auth_key(BN_new(), &BN_free);

        if (!bn_b || !bn_dh_prime || !bn_g_a || !bn_g || !bn_one || !bn_p_minus_1 || !ctx || !bn_g_b || !bn_auth_key) {
            throw std::runtime_error("AuthKeyExchange: failed to allocate OpenSSL BIGNUMs");
        }
        if (g_val <= 1) {
            throw std::runtime_error("AuthKeyExchange: invalid DH generator g");
        }
        BN_set_word(bn_g.get(), static_cast<BN_ULONG>(g_val));
        BN_one(bn_one.get());
        BN_sub(bn_p_minus_1.get(), bn_dh_prime.get(), bn_one.get());

        // Validate 1 < g < p - 1 and 1 < g_a < p - 1
        if (BN_cmp(bn_g.get(), bn_one.get()) <= 0 || BN_cmp(bn_g.get(), bn_p_minus_1.get()) >= 0) {
            throw std::runtime_error("AuthKeyExchange: g out of safe range");
        }
        if (BN_cmp(bn_g_a.get(), bn_one.get()) <= 0 || BN_cmp(bn_g_a.get(), bn_p_minus_1.get()) >= 0) {
            throw std::runtime_error("AuthKeyExchange: g_a out of safe range (1, p-1)");
        }

        if (BN_mod_exp(bn_g_b.get(), bn_g.get(), bn_b.get(), bn_dh_prime.get(), ctx.get()) != 1 ||
            BN_mod_exp(bn_auth_key.get(), bn_g_a.get(), bn_b.get(), bn_dh_prime.get(), ctx.get()) != 1) {
            throw std::runtime_error("AuthKeyExchange: DH BN_mod_exp failed");
        }

        if (BN_cmp(bn_g_b.get(), bn_one.get()) <= 0 || BN_cmp(bn_g_b.get(), bn_p_minus_1.get()) >= 0) {
            throw std::runtime_error("AuthKeyExchange: g_b out of safe range (1, p-1)");
        }

        if (BN_num_bits(bn_dh_prime.get()) < 2048) {
            throw std::runtime_error("AuthKeyExchange: dh_prime must be at least 2048 bits");
        }
        if (BN_check_prime(bn_dh_prime.get(), ctx.get(), nullptr) != 1) {
            throw std::runtime_error("AuthKeyExchange: dh_prime is not prime");
        }

        // Enforce 2^(bits-64) <= g_a, g_b <= dh_prime - 2^(bits-64)
        {
            BnPtr bn_safety_min(BN_new(), &BN_free);
            BnPtr bn_safety_max(BN_new(), &BN_free);
            BN_one(bn_safety_min.get());
            BN_lshift(bn_safety_min.get(), bn_safety_min.get(), BN_num_bits(bn_dh_prime.get()) - 64);
            BN_sub(bn_safety_max.get(), bn_dh_prime.get(), bn_safety_min.get());
            if (BN_cmp(bn_g_a.get(), bn_safety_min.get()) < 0 || BN_cmp(bn_g_a.get(), bn_safety_max.get()) > 0 ||
                BN_cmp(bn_g_b.get(), bn_safety_min.get()) < 0 || BN_cmp(bn_g_b.get(), bn_safety_max.get()) > 0) {
                throw std::runtime_error("AuthKeyExchange: g_a or g_b failed 2^(2048-64) DH safety check");
            }
        }

        const size_t prime_bytes = std::max<size_t>(256, static_cast<size_t>(BN_num_bytes(bn_dh_prime.get())));
        std::vector<uint8_t> g_b_bytes(static_cast<size_t>(BN_num_bytes(bn_g_b.get())));
        BN_bn2bin(bn_g_b.get(), g_b_bytes.data());

        std::vector<uint8_t> auth_key_bytes(prime_bytes, 0);
        const int ak_len = BN_num_bytes(bn_auth_key.get());
        BN_bn2bin(bn_auth_key.get(), auth_key_bytes.data() + (prime_bytes - static_cast<size_t>(ak_len)));

        mtproto::tl::client_DH_inner_data client_dh_inner;
        client_dh_inner.nonce = nonce;
        client_dh_inner.server_nonce = server_nonce;
        client_dh_inner.retry_id = 0;
        client_dh_inner.g_b = std::string(g_b_bytes.begin(), g_b_bytes.end());

        BinaryWriter client_dh_w;
        client_dh_inner.serialize(client_dh_w);
        std::vector<uint8_t> client_dh_padded = mtproto_aes_pad(client_dh_w.release_buffer());
        std::vector<uint8_t> client_dh_encrypted = crypto::aes_ige_encrypt(client_dh_padded, aes_key, aes_iv);

        mtproto::tl::set_client_DH_params set_dh;
        set_dh.nonce = nonce;
        set_dh.server_nonce = server_nonce;
        set_dh.encrypted_data = std::string(client_dh_encrypted.begin(), client_dh_encrypted.end());

        BinaryWriter set_dh_w;
        set_dh.serialize(set_dh_w);
        co_await transport_.send(wrap_unencrypted(set_dh_w.release_buffer()));

        auto dh_gen_resp = unwrap_unencrypted(co_await transport_.receive());
        BinaryReader dh_gen_reader(dh_gen_resp);
        auto dh_gen_obj = mtproto::tl::IMTProtoObject::deserialize(dh_gen_reader);

        auto auth_key_sha1 = crypto::sha1(auth_key_bytes);
        auto verify_new_nonce_hash = [&](uint8_t prefix_byte, const std::array<uint8_t, 16>& received) {
            std::vector<uint8_t> buf;
            buf.reserve(32 + 1 + 8);
            buf.insert(buf.end(), new_nonce_vec.begin(), new_nonce_vec.end());
            buf.push_back(prefix_byte);
            buf.insert(buf.end(), auth_key_sha1.begin(), auth_key_sha1.begin() + 8);
            auto digest = crypto::sha1(buf);
            if (!std::equal(digest.begin() + 4, digest.begin() + 20, received.begin())) {
                throw std::runtime_error("AuthKeyExchange: new_nonce_hash verification failed");
            }
        };

        if (auto ok = std::dynamic_pointer_cast<mtproto::tl::dh_gen_ok>(dh_gen_obj)) {
            if (ok->nonce != nonce || ok->server_nonce != server_nonce) {
                throw std::runtime_error("AuthKeyExchange: dh_gen_ok nonce mismatch");
            }
            verify_new_nonce_hash(1, ok->new_nonce_hash1);
        } else if (auto retry = std::dynamic_pointer_cast<mtproto::tl::dh_gen_retry>(dh_gen_obj)) {
            verify_new_nonce_hash(2, retry->new_nonce_hash2);
            throw std::runtime_error("AuthKeyExchange: server requested dh_gen_retry");
        } else if (auto fail = std::dynamic_pointer_cast<mtproto::tl::dh_gen_fail>(dh_gen_obj)) {
            verify_new_nonce_hash(3, fail->new_nonce_hash3);
            throw std::runtime_error("AuthKeyExchange: server returned dh_gen_fail");
        } else {
            throw std::runtime_error("AuthKeyExchange: unexpected Set_client_DH_params_answer constructor");
        }

        AuthKeyResult result;
        result.auth_key = std::move(auth_key_bytes);

        uint64_t new_nonce_prefix = 0;
        uint64_t server_nonce_prefix = 0;
        std::memcpy(&new_nonce_prefix, new_nonce.data(), 8);
        std::memcpy(&server_nonce_prefix, server_nonce.data(), 8);
        result.server_salt = new_nonce_prefix ^ server_nonce_prefix;

        const auto now_sec = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        result.time_offset = static_cast<int64_t>(server_time) - static_cast<int64_t>(now_sec);

        co_return result;
    }

private:
    net::TcpTransport& transport_;
    int32_t dc_id_ = 2;
    std::vector<RsaPublicKeyEntry> rsa_keys_;

    static std::vector<uint8_t> hex_to_bytes(const char* hex) {
        const size_t len = std::strlen(hex);
        std::vector<uint8_t> out;
        out.reserve(len / 2);
        for (size_t i = 0; i + 1 < len; i += 2) {
            auto hex_val = [](char c) -> uint8_t {
                if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
                if (c >= 'a' && c <= 'f') return static_cast<uint8_t>(10 + c - 'a');
                if (c >= 'A' && c <= 'F') return static_cast<uint8_t>(10 + c - 'A');
                throw std::invalid_argument("Invalid hex character in RSA modulus");
            };
            out.push_back(static_cast<uint8_t>((hex_val(hex[i]) << 4) | hex_val(hex[i + 1])));
        }
        return out;
    }

    void init_default_rsa_keys() {
        const std::vector<uint8_t> exp_65537 = {0x01, 0x00, 0x01};
        struct Spec {
            uint64_t fp;
            bool is_old;
            const char* n_hex;
        };
        static const Spec kSpecs[] = {
            {0x0bc35f3509f7b7a5ULL, false,
             "AEEC36C8FFC109CB099624685B97815415657BD76D8C9C3E398103D7AD16C9BB"
             "A6F525ED0412D7AE2C2DE2B44E77D72CBF4B7438709A4E646A05C43427C7F184"
             "DEBF72947519680E651500890C6832796DD11F772C25FF8F576755AFE055B0A3"
             "752C696EB7D8DA0D8BE1FAF38C9BDD97CE0A77D3916230C4032167100EDD0F9E"
             "7A3A9B602D04367B689536AF0D64B613CCBA7962939D3B57682BEB6DAE5B6081"
             "30B2E52ACA78BA023CF6CE806B1DC49C72CF928A7199D22E3D7AC84E47BC9427"
             "D0236945D10DBD15177BAB413FBF0EDFDA09F014C7A7DA088DDE9759702CA760"
             "AF2B8E4E97CC055C617BD74C3D97008635B98DC4D621B4891DA9FB0473047927"},
            {0x15ae5fa8b5529542ULL, false,
             "BDF2C77D81F6AFD47BD30F29AC76E55ADFE70E487E5E48297E5A9055C9C07D2B"
             "93B4ED3994D3ECA5098BF18D978D54F8B7C713EB10247607E69AF9EF44F38E28"
             "F8B439F257A11572945CC0406FE3F37BB92B79112DB69EEDF2DC71584A661638"
             "EA5BECB9E23585074B80D57D9F5710DD30D2DA940E0ADA2F1B878397DC1A72B5"
             "CE2531B6F7DD158E09C828D03450CA0FF8A174DEACEBCAA22DDE84EF66AD370F"
             "259D18AF806638012DA0CA4A70BAA83D9C158F3552BC9158E69BF332A45809E1"
             "C36905A5CAA12348DD57941A482131BE7B2355A5F4635374F3BD3DDF5FF925BF"
             "4809EE27C1E67D9120C5FE08A9DE458B1B4A3C5D0A428437F2BECA81F4E2D5FF"},
            {0xaeae98e13cd7f94fULL, false,
             "B3F762B739BE98F343EB1921CF0148CFA27FF7AF02B6471213FED9DAA0098976"
             "E667750324F1ABCEA4C31E43B7D11F1579133F2B3D9FE27474E462058884E5E1"
             "B123BE9CBBC6A443B2925C08520E7325E6F1A6D50E117EB61EA49D2534C8BB4D"
             "2AE4153FABE832B9EDF4C5755FDD8B19940B81D1D96CF433D19E6A22968A85DC"
             "80F0312F596BD2530C1CFB28B5FE019AC9BC25CD9C2A5D8A0F3A1C0C79BCCA52"
             "4D315B5E21B5C26B46BABE3D75D06D1CD33329EC782A0F22891ED1DB42A1D6C0"
             "DEA431428BC4D7AABDCF3E0EB6FDA4E23EB7733E7727E9A1915580796C55188D"
             "2596D2665AD1182BA7ABF15AAA5A8B779EA996317A20AE044B820BFF35B6E8A1"},
            {0x5a181b2235057d98ULL, false,
             "BE6A71558EE577FF03023CFA17AAB4E6C86383CFF8A7AD38EDB9FAFE6F323F2D"
             "5106CBC8CAFB83B869CFFD1CCF121CD743D509E589E68765C96601E813DC5B9D"
             "FC4BE415C7A6526132D0035CA33D6D6075D4F535122A1CDFE017041F1088D141"
             "9F65C8E5490EE613E16DBF662698C0F54870F0475FA893FC41EB55B08FF1AC21"
             "1BC045DED31BE27D12C96D8D3CFC6A7AE8AA50BF2EE0F30ED507CC2581E3DEC5"
             "6DE94F5DC0A7ABEE0BE990B893F2887BD2C6310A1E0A9E3E38BD34FDED254150"
             "8DC102A9C9B4C95EFFD9DD2DFE96C29BE647D6C69D66CA500843CFAED6E44019"
             "6F1DBE0E2E22163C61CA48C79116FA77216726749A976A1C4B0944B5121E8C01"},
            {0xc3b42b026ce86b21ULL, true,
             "C150023E2F70DB7985DED064759CFECF0AF328E69A41DAF4D6F01B538135A6F9"
             "1F8F8B2A0EC9BA9720CE352EFCF6C5680FFC424BD634864902DE0B4BD6D49F4E"
             "580230E3AE97D95C8B19442B3C0A10D8F5633FECEDD6926A7F6DAB0DDB7D457F"
             "9EA81B8465FCD6FFFEED114011DF91C059CAEDAF97625F6C96ECC74725556934"
             "EF781D866B34F011FCE4D835A090196E9A5F0E4449AF7EB697DDB9076494CA5F"
             "81104A305B6DD27665722C46B60E5DF680FB16B210607EF217652E60236C255F"
             "6A28315F4083A96791D7214BF64C1DF4FD0DB1944FB26A2A57031B32EEE64AD1"
             "5A8BA68885CDE74A5BFC920F6ABF59BA5C75506373E7130F9042DA922179251F"},
            {0x9a996a1db11c729bULL, true,
             "C6AEDA78B02A251DB4B6441031F467FA871FAED32526C436524B1FB3B5DCA28E"
             "FB8C089DD1B46D92C895993D87108254951C5F001A0F055F3063DCD14D431A30"
             "0EB9E29517E359A1C9537E5E87AB1B116FAECF5D17546EBC21DB234D9D336A69"
             "3EFCB2B6FBCCA1E7D1A0BE414DCA408A11609B9C4269A920B09FED1F9A1597BE"
             "02761430F09E4BC48FCAFBE289054C99DBA51B6B5EB7D9C3A2AB4E490545B467"
             "6BD620E93804BCAC93BF94F73F92C729CA899477FF17625EF14A934D51DC11D5"
             "F8650A3364586B3A52FCFF2FEDEC8A8406CAC4E751705A472E55707E3C8CD559"
             "4342B119C6C3293532D85DBE9271ED54A2FD18B4DC79C04A30951107D5639397"},
            {0xb05b2a6f70cdea78ULL, true,
             "B1066749655935F0A5936F517034C943BEA7F3365A8931AE52C8BCB14856F004"
             "B83D26CF2839BE0F22607470D67481771C1CE5EC31DE16B20BBAA4ECD2F7D2EC"
             "F6B6356F27501C226984263EDC046B89FB6D3981546B01D7BD34FEDCFCC1058E"
             "2D494BDA732FF813E50E1C6AE249890B225F82B22B1E55FCB063DC3C0E18E91C"
             "28D0C4AA627DEC8353EEE6038A95A4FD1CA984EB09F94AEB7A2220635A8CEB45"
             "0EA7E61D915CDB4EECEDAA083AA3801DAF071855EC1FB38516CB6C2996D2D60C"
             "0ECBCFA57E4CF1FB0ED39B2F37E94AB4202ECF595E167B3CA62669A6DA520859"
             "FB6D6C6203DFDFC79C75EC3EE97DA8774B2DA903E3435F2CD294670A75A526C1"},
            {0x71e025b6c76033e3ULL, true,
             "C2A8C55B4A62E2B78A19B91CF692BCDC4BA7C23FE4D06F194E2A0C30F6D9996F"
             "7D1A2BCC89BC1AC4333D44359A6C433252D1A8402D9970378B5912B75BC8CC3F"
             "A76710A025BCB9032DF0B87D7607CC53B928712A174EA2A80A8176623588119D"
             "42FFCE40205C6D72160860D8D80B22A8B8651907CF388EFFBEF29CD7CF2B4EB8"
             "A872052DA1351CFE7FEC214CE48304EA472BD66329D60115B3420D08F6894B04"
             "10B6AB9450249967617670C932F7CBDB5D6FBCCE1E492C595F483109999B2661"
             "FCDEEC31B196429B7834C7211A93C6789D9EE601C18C39E521FDA9D7264E61E5"
             "18ADD6F0712D2D5228204B851E13C4F322E5C5431C3B7F31089668486AADC59F"},
        };
        for (const auto& s : kSpecs) {
            rsa_keys_.push_back(RsaPublicKeyEntry{s.fp, s.is_old, hex_to_bytes(s.n_hex), exp_65537});
        }
    }

    const RsaPublicKeyEntry* select_rsa_key(const std::vector<int64_t>& server_fps) const {
        // First pass: prefer current (is_old == false) keys
        for (bool accept_old : {false, true}) {
            for (int64_t fp_signed : server_fps) {
                const uint64_t fp = static_cast<uint64_t>(fp_signed);
                for (const auto& entry : rsa_keys_) {
                    if (entry.is_old == accept_old && entry.fingerprint == fp) {
                        return &entry;
                    }
                }
            }
        }
        return nullptr;
    }

    static std::vector<uint8_t> to_bytes(uint64_t val) {
        std::vector<uint8_t> res;
        while (val > 0) {
            res.insert(res.begin(), static_cast<uint8_t>(val & 0xFF));
            val >>= 8;
        }
        if (res.empty()) res.push_back(0);
        return res;
    }

    static std::vector<uint8_t> wrap_unencrypted(const std::vector<uint8_t>& payload) {
        BinaryWriter writer;
        writer.write_int64(0);
        writer.write_int64(0);
        writer.write_int32(static_cast<int32_t>(payload.size()));
        writer.write_raw(payload);
        return writer.release_buffer();
    }

    static std::vector<uint8_t> unwrap_unencrypted(const std::vector<uint8_t>& msg) {
        BinaryReader reader(msg);
        const uint64_t akid = reader.read_uint64();
        if (akid != 0) {
            throw std::runtime_error("AuthKeyExchange: non-zero auth_key_id in unencrypted handshake message");
        }
        (void)reader.read_int64(); // msg_id
        uint32_t length = reader.read_uint32();
        return reader.read_raw(length);
    }

    static std::vector<uint8_t> mtproto_rsa_pad(const std::vector<uint8_t>& data, size_t modulus_len) {
        std::vector<uint8_t> hash = crypto::sha1(data);
        if (hash.size() + data.size() >= modulus_len) {
            throw std::runtime_error("AuthKeyExchange: RSA plaintext larger than modulus");
        }
        std::vector<uint8_t> res;
        res.reserve(modulus_len - 1);
        res.insert(res.end(), hash.begin(), hash.end());
        res.insert(res.end(), data.begin(), data.end());
        const size_t pad_len = (modulus_len - 1) - res.size();
        auto pad = crypto::random_bytes(pad_len);
        res.insert(res.end(), pad.begin(), pad.end());
        return res;
    }

    static std::vector<uint8_t> mtproto_aes_pad(const std::vector<uint8_t>& data) {
        std::vector<uint8_t> hash = crypto::sha1(data);
        std::vector<uint8_t> res;
        res.insert(res.end(), hash.begin(), hash.end());
        res.insert(res.end(), data.begin(), data.end());
        const size_t rem = res.size() % 16;
        if (rem != 0) {
            auto pad = crypto::random_bytes(16 - rem);
            res.insert(res.end(), pad.begin(), pad.end());
        }
        return res;
    }

    static std::vector<uint8_t> concat(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
        std::vector<uint8_t> res;
        res.reserve(a.size() + b.size());
        res.insert(res.end(), a.begin(), a.end());
        res.insert(res.end(), b.begin(), b.end());
        return res;
    }

    static std::pair<std::vector<uint8_t>, std::vector<uint8_t>> compute_aes_key_iv(
        const std::vector<uint8_t>& server_nonce,
        const std::vector<uint8_t>& new_nonce) {
        auto hash1 = crypto::sha1(concat(new_nonce, server_nonce));
        auto hash2 = crypto::sha1(concat(server_nonce, new_nonce));
        auto hash3 = crypto::sha1(concat(new_nonce, new_nonce));

        std::vector<uint8_t> aes_key;
        aes_key.reserve(32);
        aes_key.insert(aes_key.end(), hash1.begin(), hash1.end());
        aes_key.insert(aes_key.end(), hash2.begin(), hash2.begin() + 12);

        std::vector<uint8_t> aes_iv;
        aes_iv.reserve(32);
        aes_iv.insert(aes_iv.end(), hash2.begin() + 12, hash2.end());
        aes_iv.insert(aes_iv.end(), hash3.begin(), hash3.end());
        aes_iv.insert(aes_iv.end(), new_nonce.begin(), new_nonce.begin() + 4);

        return {std::move(aes_key), std::move(aes_iv)};
    }
};

} // namespace auragram::auth
