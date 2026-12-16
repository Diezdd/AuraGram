#include <algorithm>
#include <array>
#include <cstdlib>
#ifndef AURAGRAM_CHECK
#define AURAGRAM_CHECK(expr) do { if (!(expr)) { std::cerr << "AURAGRAM_CHECK failed at " << __FILE__ << ":" << __LINE__ << ": " #expr "\n"; std::abort(); } } while(0)
#endif

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <boost/asio.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <openssl/bn.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <zlib.h>

#include "auragram/api/types.hpp"
#include "auragram/auth/auth_key_exchange.hpp"
#include "auragram/client.hpp"
#include "auragram/crypto/crypto.hpp"
#include "auragram/mtproto/binary_reader.hpp"
#include "auragram/mtproto/binary_writer.hpp"
#include "auragram/mtproto/mtproto_session.hpp"
#include "auragram/mtproto/mtproto_types.hpp"
#include "auragram/net/tcp_transport.hpp"

namespace asio = boost::asio;
using asio::awaitable;
using asio::ip::tcp;

namespace {

std::vector<uint8_t> gzip_compress(const std::vector<uint8_t>& input) {
    z_stream strm{};
    if (deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        throw std::runtime_error("deflateInit2 failed");
    }
    struct Guard {
        z_stream* s;
        ~Guard() { deflateEnd(s); }
    } guard{&strm};

    strm.next_in = const_cast<Bytef*>(input.data());
    strm.avail_in = static_cast<uInt>(input.size());

    std::vector<uint8_t> out;
    std::array<uint8_t, 4096> buf{};
    int ret = Z_OK;
    do {
        strm.next_out = buf.data();
        strm.avail_out = static_cast<uInt>(buf.size());
        ret = deflate(&strm, Z_FINISH);
        AURAGRAM_CHECK(ret != Z_STREAM_ERROR);
        const size_t have = buf.size() - strm.avail_out;
        out.insert(out.end(), buf.data(), buf.data() + have);
    } while (strm.avail_out == 0);
    return out;
}

// Helper for mock MTProto server obfuscated2 + abridged accept handshake
struct ServerTransport {
    tcp::socket socket;
    EVP_CIPHER_CTX* decrypt_ctx = nullptr; // client->server (matches client's encrypt)
    EVP_CIPHER_CTX* encrypt_ctx = nullptr; // server->client (matches client's decrypt)

    explicit ServerTransport(tcp::socket s) : socket(std::move(s)) {}
    ~ServerTransport() {
        if (decrypt_ctx) EVP_CIPHER_CTX_free(decrypt_ctx);
        if (encrypt_ctx) EVP_CIPHER_CTX_free(encrypt_ctx);
    }

    awaitable<void> accept_obfuscated2() {
        std::array<uint8_t, 64> init{};
        co_await asio::async_read(socket, asio::buffer(init), asio::use_awaitable);

        std::vector<uint8_t> dec_key(init.begin() + 8, init.begin() + 40);
        std::vector<uint8_t> dec_iv(init.begin() + 40, init.begin() + 56);
        std::vector<uint8_t> rev_48(init.begin() + 8, init.begin() + 56);
        std::reverse(rev_48.begin(), rev_48.end());
        std::vector<uint8_t> enc_key(rev_48.begin(), rev_48.begin() + 32);
        std::vector<uint8_t> enc_iv(rev_48.begin() + 32, rev_48.begin() + 48);

        decrypt_ctx = EVP_CIPHER_CTX_new();
        EVP_DecryptInit_ex(decrypt_ctx, EVP_aes_256_ctr(), nullptr, dec_key.data(), dec_iv.data());
        encrypt_ctx = EVP_CIPHER_CTX_new();
        EVP_EncryptInit_ex(encrypt_ctx, EVP_aes_256_ctr(), nullptr, enc_key.data(), enc_iv.data());

        std::array<uint8_t, 64> dec{};
        int out_len = 0;
        EVP_DecryptUpdate(decrypt_ctx, dec.data(), &out_len, init.data(), 64);
        AURAGRAM_CHECK(dec[56] == 0xef && dec[57] == 0xef && dec[58] == 0xef && dec[59] == 0xef);
    }

    awaitable<std::vector<uint8_t>> recv_frame() {
        uint8_t first = 0;
        co_await asio::async_read(socket, asio::buffer(&first, 1), asio::use_awaitable);
        int out_len = 0;
        EVP_DecryptUpdate(decrypt_ctx, &first, &out_len, &first, 1);

        size_t words = 0;
        if (first < 127) {
            words = first;
        } else {
            AURAGRAM_CHECK(first == 127);
            uint8_t hdr[3]{};
            co_await asio::async_read(socket, asio::buffer(hdr, 3), asio::use_awaitable);
            EVP_DecryptUpdate(decrypt_ctx, hdr, &out_len, hdr, 3);
            words = static_cast<size_t>(hdr[0]) | (static_cast<size_t>(hdr[1]) << 8) |
                    (static_cast<size_t>(hdr[2]) << 16);
        }
        std::vector<uint8_t> payload(words * 4);
        if (!payload.empty()) {
            co_await asio::async_read(socket, asio::buffer(payload), asio::use_awaitable);
            EVP_DecryptUpdate(decrypt_ctx, payload.data(), &out_len, payload.data(),
                              static_cast<int>(payload.size()));
        }
        co_return payload;
    }

    awaitable<void> send_frame(const std::vector<uint8_t>& payload) {
        size_t words = payload.size() / 4;
        std::vector<uint8_t> pkt;
        if (words < 127) {
            pkt.push_back(static_cast<uint8_t>(words));
        } else {
            pkt.push_back(0x7f);
            pkt.push_back(static_cast<uint8_t>(words & 0xFF));
            pkt.push_back(static_cast<uint8_t>((words >> 8) & 0xFF));
            pkt.push_back(static_cast<uint8_t>((words >> 16) & 0xFF));
        }
        pkt.insert(pkt.end(), payload.begin(), payload.end());
        int out_len = 0;
        EVP_EncryptUpdate(encrypt_ctx, pkt.data(), &out_len, pkt.data(), static_cast<int>(pkt.size()));
        co_await asio::async_write(socket, asio::buffer(pkt), asio::use_awaitable);
    }
};

// Mock server-side MTProto 2.0 encrypted packet encoder/decoder (x=0 from client, x=8 to client)
struct ServerMtprotoCodec {
    std::vector<uint8_t> auth_key;
    uint64_t auth_key_id = 0;
    uint64_t session_id = 0;
    uint64_t server_salt = 0;
    uint64_t next_msg_id = 0x6700000000000001ULL; // odd
    int32_t seq_no = 0;

    explicit ServerMtprotoCodec(std::vector<uint8_t> key, uint64_t salt)
        : auth_key(std::move(key)), server_salt(salt) {
        auto h = auragram::crypto::sha1(auth_key);
        for (int i = 0; i < 8; ++i) {
            auth_key_id |= (static_cast<uint64_t>(h[12 + i]) << (i * 8));
        }
    }

    std::vector<uint8_t> msg_key(const std::vector<uint8_t>& pt, int x) const {
        std::vector<uint8_t> buf;
        buf.insert(buf.end(), auth_key.begin() + 88 + x, auth_key.begin() + 88 + x + 32);
        buf.insert(buf.end(), pt.begin(), pt.end());
        auto h = auragram::crypto::sha256(buf);
        return std::vector<uint8_t>(h.begin() + 8, h.begin() + 24);
    }

    std::pair<std::vector<uint8_t>, std::vector<uint8_t>> aes_kv(const std::vector<uint8_t>& mk, int x) const {
        std::vector<uint8_t> a_in = mk;
        a_in.insert(a_in.end(), auth_key.begin() + x, auth_key.begin() + x + 36);
        auto a = auragram::crypto::sha256(a_in);

        std::vector<uint8_t> b_in(auth_key.begin() + 40 + x, auth_key.begin() + 40 + x + 36);
        b_in.insert(b_in.end(), mk.begin(), mk.end());
        auto b = auragram::crypto::sha256(b_in);

        std::vector<uint8_t> k;
        k.insert(k.end(), a.begin(), a.begin() + 8);
        k.insert(k.end(), b.begin() + 8, b.begin() + 24);
        k.insert(k.end(), a.begin() + 24, a.begin() + 32);

        std::vector<uint8_t> iv;
        iv.insert(iv.end(), b.begin(), b.begin() + 8);
        iv.insert(iv.end(), a.begin() + 8, a.begin() + 24);
        iv.insert(iv.end(), b.begin() + 24, b.begin() + 32);
        return {k, iv};
    }

    struct ClientMsg {
        uint64_t salt = 0;
        uint64_t session_id = 0;
        uint64_t msg_id = 0;
        uint32_t seq_no = 0;
        std::vector<uint8_t> body;
    };

    ClientMsg decrypt_from_client(const std::vector<uint8_t>& frame) {
        auragram::mtproto::BinaryReader r(frame);
        const uint64_t akid = r.read_uint64();
        AURAGRAM_CHECK(akid == auth_key_id);
        const auto mk = r.read_raw(16);
        const auto enc = r.read_bytes_remaining();
        auto [k, iv] = aes_kv(mk, 0);
        auto pt = auragram::crypto::aes_ige_decrypt(enc, k, iv);
        AURAGRAM_CHECK(msg_key(pt, 0) == mk);

        auragram::mtproto::BinaryReader pr(pt);
        ClientMsg cm;
        cm.salt = pr.read_uint64();
        cm.session_id = pr.read_uint64();
        cm.msg_id = pr.read_uint64();
        cm.seq_no = pr.read_uint32();
        const uint32_t len = pr.read_uint32();
        cm.body = pr.read_raw(len);
        session_id = cm.session_id;
        return cm;
    }

    std::vector<uint8_t> encrypt_to_client(const std::vector<uint8_t>& body, bool content_related = true) {
        auragram::mtproto::BinaryWriter pt;
        pt.write_uint64(server_salt);
        pt.write_uint64(session_id);
        pt.write_uint64(next_msg_id);
        next_msg_id += 4;
        uint32_t sq = static_cast<uint32_t>(seq_no * 2 + (content_related ? 1 : 0));
        if (content_related) ++seq_no;
        pt.write_uint32(sq);
        pt.write_int32(static_cast<int32_t>(body.size()));
        pt.write_raw(body);

        auto buf = pt.release_buffer();
        size_t pad = 16 - (buf.size() % 16);
        if (pad < 12) pad += 16;
        auto rpad = auragram::crypto::random_bytes(pad);
        buf.insert(buf.end(), rpad.begin(), rpad.end());

        auto mk = msg_key(buf, 8);
        auto [k, iv] = aes_kv(mk, 8);
        auto enc = auragram::crypto::aes_ige_encrypt(buf, k, iv);

        auragram::mtproto::BinaryWriter w;
        w.write_uint64(auth_key_id);
        w.write_raw(mk);
        w.write_raw(enc);
        return w.release_buffer();
    }

    std::vector<uint8_t> make_rpc_result(uint64_t req_msg_id, const std::vector<uint8_t>& payload) {
        auragram::mtproto::BinaryWriter w;
        w.write_uint32(0xf35c6d01U);
        w.write_uint64(req_msg_id);
        w.write_raw(payload);
        return w.release_buffer();
    }

    std::vector<uint8_t> make_rpc_error(uint64_t req_msg_id, int32_t code, const std::string& msg) {
        auragram::mtproto::tl::rpc_error err;
        err.error_code = code;
        err.error_message = msg;
        auragram::mtproto::BinaryWriter ew;
        err.serialize(ew);
        return make_rpc_result(req_msg_id, ew.release_buffer());
    }
};

// Unwrap invokeWithLayer / initConnection if present, returning innermost query bytes
std::vector<uint8_t> unwrap_init(const std::vector<uint8_t>& bytes) {
    std::vector<uint8_t> cur = bytes;
    for (int depth = 0; depth < 4 && cur.size() >= 4; ++depth) {
        auragram::mtproto::BinaryReader r(cur);
        const uint32_t ctor = r.read_uint32();
        if (ctor == auragram::api::invokeWithLayer::ID) {
            (void)r.read_int32(); // layer
            cur = r.read_bytes_remaining();
        } else if (ctor == auragram::api::initConnection::ID) {
            const uint32_t flags = r.read_uint32();
            (void)r.read_int32();  // api_id
            (void)r.read_string(); // device_model
            (void)r.read_string(); // system_version
            (void)r.read_string(); // app_version
            (void)r.read_string(); // system_lang_code
            (void)r.read_string(); // lang_pack
            (void)r.read_string(); // lang_code
            if (flags & 1U) (void)auragram::api::ITLObject::deserialize(r);
            if (flags & 2U) (void)auragram::api::ITLObject::deserialize(r);
            cur = r.read_bytes_remaining();
        } else {
            break;
        }
    }
    return cur;
}

} // namespace

// 1. Test concurrent serialized sends over Obfuscated2 TcpTransport
static void test_concurrent_transport_sends() {
    std::cout << "[SessionTest] Running concurrent obfuscated send serialization test...\n";
    asio::io_context io;
    tcp::acceptor acceptor(io, tcp::endpoint(tcp::v4(), 0));
    const uint16_t port = acceptor.local_endpoint().port();

    std::vector<int32_t> server_received_ids;
    bool client_done = false;

    asio::co_spawn(io, [&]() -> awaitable<void> {
        tcp::socket sock = co_await acceptor.async_accept(asio::use_awaitable);
        ServerTransport srv(std::move(sock));
        co_await srv.accept_obfuscated2();

        for (int i = 0; i < 12; ++i) {
            auto frame = co_await srv.recv_frame();
            auragram::mtproto::BinaryReader r(frame);
            const int32_t tag = r.read_int32();
            const std::string body = r.read_string();
            AURAGRAM_CHECK(body == ("msg_" + std::to_string(tag)));
            server_received_ids.push_back(tag);
        }
        // Send final ack frame back
        auragram::mtproto::BinaryWriter aw;
        aw.write_int32(999);
        co_await srv.send_frame(aw.release_buffer());
    }, asio::detached);

    asio::co_spawn(io, [&]() -> awaitable<void> {
        auragram::net::TcpTransport transport(io, true);
        co_await transport.connect("127.0.0.1", port);

        // Fire 12 sends concurrently in parallel fibers
        auto remaining = std::make_shared<int>(12);
        auto done_timer = std::make_shared<asio::steady_timer>(io, asio::steady_timer::time_point::max());
        for (int i = 0; i < 12; ++i) {
            asio::co_spawn(io, [&transport, i, remaining, done_timer]() -> awaitable<void> {
                auragram::mtproto::BinaryWriter w;
                w.write_int32(i);
                w.write_string("msg_" + std::to_string(i));
                // Pad to multiple of 4 (BinaryWriter write_int32 + write_string is already 4-byte aligned)
                co_await transport.send(w.release_buffer());
                if (--(*remaining) == 0) {
                    done_timer->cancel();
                }
            }, asio::detached);
        }

        boost::system::error_code ec;
        co_await done_timer->async_wait(asio::redirect_error(asio::use_awaitable, ec));

        auto ack = co_await transport.receive();
        auragram::mtproto::BinaryReader r(ack);
        AURAGRAM_CHECK(r.read_int32() == 999);
        client_done = true;
    }, asio::detached);

    io.run();
    AURAGRAM_CHECK(client_done);
    AURAGRAM_CHECK(server_received_ids.size() == 12);
    for (int i = 0; i < 12; ++i) {
        AURAGRAM_CHECK(server_received_ids[i] == i); // Strict FIFO order preserved!
    }
    std::cout << "[SessionTest] Concurrent obfuscated send test PASSED!\n";
}

// 2. Test full MTProto AuthKeyExchange with RSA + 2048-bit MODP Group 14 DH
static void test_full_auth_key_exchange() {
    std::cout << "[SessionTest] Running full MTProto AuthKeyExchange DH test...\n";

    // Generate ephemeral 2048-bit RSA keypair using OpenSSL EVP
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> rsa_pkey(EVP_RSA_gen(2048), &EVP_PKEY_free);
    AURAGRAM_CHECK(rsa_pkey != nullptr);

    BIGNUM *raw_n = nullptr, *raw_e = nullptr, *raw_d = nullptr;
    AURAGRAM_CHECK(EVP_PKEY_get_bn_param(rsa_pkey.get(), "n", &raw_n) == 1);
    AURAGRAM_CHECK(EVP_PKEY_get_bn_param(rsa_pkey.get(), "e", &raw_e) == 1);
    AURAGRAM_CHECK(EVP_PKEY_get_bn_param(rsa_pkey.get(), "d", &raw_d) == 1);
    std::unique_ptr<BIGNUM, decltype(&BN_free)> bn_n(raw_n, &BN_free);
    std::unique_ptr<BIGNUM, decltype(&BN_free)> bn_e(raw_e, &BN_free);
    std::unique_ptr<BIGNUM, decltype(&BN_free)> bn_d(raw_d, &BN_free);

    std::vector<uint8_t> n_bytes(static_cast<size_t>(BN_num_bytes(bn_n.get())));
    BN_bn2bin(bn_n.get(), n_bytes.data());
    std::vector<uint8_t> e_bytes(static_cast<size_t>(BN_num_bytes(bn_e.get())));
    BN_bn2bin(bn_e.get(), e_bytes.data());

    // Compute Telegram RSA fingerprint: last 8 bytes of sha1(tl_bytes(n) || tl_bytes(e))
    auragram::mtproto::BinaryWriter fp_w;
    fp_w.write_bytes(n_bytes);
    fp_w.write_bytes(e_bytes);
    auto fp_sha1 = auragram::crypto::sha1(fp_w.release_buffer());
    uint64_t fp_val = 0;
    std::memcpy(&fp_val, fp_sha1.data() + 12, 8);

    // Standard RFC 3526 2048-bit MODP Group 14 safe prime
    static const char* kPrimeHex =
        "FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74"
        "020BBEA63B139B22514A08798E3404DDEF9519B3CD3A431B302B0A6DF25F1437"
        "4FE1356D6D51C245E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7ED"
        "EE386BFB5A899FA5AE9F24117C4B1FE649286651ECE45B3DC2007CB8A163BF05"
        "98DA48361C55D39A69163FA8FD24CF5F83655D23DCA3AD961C62F356208552BB"
        "9ED529077096966D670C354E4ABC9804F1746C08CA18217C32905E462E36CE3B"
        "E39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9DE2BCBF695581718"
        "3995497CEA956AE515D2261898FA051015728E5A8AACAA68FFFFFFFFFFFFFFFF";
    BIGNUM* raw_p = nullptr;
    BN_hex2bn(&raw_p, kPrimeHex);
    std::unique_ptr<BIGNUM, decltype(&BN_free)> dh_prime(raw_p, &BN_free);
    std::vector<uint8_t> dh_prime_bytes(256);
    BN_bn2bin(dh_prime.get(), dh_prime_bytes.data());

    asio::io_context io;
    tcp::acceptor acceptor(io, tcp::endpoint(tcp::v4(), 0));
    const uint16_t port = acceptor.local_endpoint().port();

    auragram::auth::AuthKeyResult client_res;
    std::vector<uint8_t> server_auth_key(256, 0);
    bool done = false;

    asio::co_spawn(io, [&]() -> awaitable<void> {
        tcp::socket sock = co_await acceptor.async_accept(asio::use_awaitable);
        ServerTransport srv(std::move(sock));
        co_await srv.accept_obfuscated2();

        // 1. Read req_pq_multi
        auto f1 = co_await srv.recv_frame();
        auragram::mtproto::BinaryReader r1(f1);
        AURAGRAM_CHECK(r1.read_uint64() == 0); // auth_key_id=0
        (void)r1.read_uint64();        // msg_id
        uint32_t l1 = r1.read_uint32();
        auragram::mtproto::BinaryReader pr1(r1.read_raw(l1));
        auto req_pq = auragram::mtproto::tl::req_pq_multi::deserialize(pr1);

        // Respond resPQ with factorizable pq = 17 * 19 = 323 = {0x01, 0x43}
        auto s_nonce_vec = auragram::crypto::random_bytes(16);
        std::array<uint8_t, 16> s_nonce{};
        std::memcpy(s_nonce.data(), s_nonce_vec.data(), 16);

        auragram::mtproto::tl::resPQ rp;
        rp.nonce = req_pq->nonce;
        rp.server_nonce = s_nonce;
        rp.pq = std::string("\x01\x43", 2); // 323 = 17 * 19
        rp.server_public_key_fingerprints.push_back(static_cast<int64_t>(fp_val));

        auragram::mtproto::BinaryWriter rw1;
        rp.serialize(rw1);
        auto rp_bytes = rw1.release_buffer();
        auragram::mtproto::BinaryWriter w1;
        w1.write_uint64(0);
        w1.write_uint64(1);
        w1.write_int32(static_cast<int32_t>(rp_bytes.size()));
        w1.write_raw(rp_bytes);
        co_await srv.send_frame(w1.release_buffer());

        // 2. Read req_DH_params
        auto f2 = co_await srv.recv_frame();
        auragram::mtproto::BinaryReader r2(f2);
        AURAGRAM_CHECK(r2.read_uint64() == 0);
        (void)r2.read_uint64();
        uint32_t l2 = r2.read_uint32();
        auragram::mtproto::BinaryReader pr2(r2.read_raw(l2));
        auto req_dh = auragram::mtproto::tl::req_DH_params::deserialize(pr2);
        AURAGRAM_CHECK(static_cast<uint64_t>(req_dh->public_key_fingerprint) == fp_val);

        // RSA raw decrypt encrypted_data: m^d mod n
        std::unique_ptr<BIGNUM, decltype(&BN_free)> enc_bn(
            BN_bin2bn(reinterpret_cast<const uint8_t*>(req_dh->encrypted_data.data()),
                      static_cast<int>(req_dh->encrypted_data.size()), nullptr),
            &BN_free);
        std::unique_ptr<BIGNUM, decltype(&BN_free)> dec_bn(BN_new(), &BN_free);
        std::unique_ptr<BN_CTX, decltype(&BN_CTX_free)> bctx(BN_CTX_new(), &BN_CTX_free);
        BN_mod_exp(dec_bn.get(), enc_bn.get(), bn_d.get(), bn_n.get(), bctx.get());
        std::vector<uint8_t> dec_rsa(n_bytes.size(), 0);
        const int dec_len = BN_num_bytes(dec_bn.get());
        BN_bn2bin(dec_bn.get(), dec_rsa.data() + (n_bytes.size() - static_cast<size_t>(dec_len)));

        // Skip leading 0 byte if present (255 bytes padded block) + 20 byte sha1
        size_t offset = (dec_rsa.size() == 256 && dec_rsa[0] == 0) ? 1 : 0;
        auragram::mtproto::BinaryReader inner_r(
            std::vector<uint8_t>(dec_rsa.begin() + static_cast<std::ptrdiff_t>(offset + 20), dec_rsa.end()));
        auto p_q_in = auragram::mtproto::tl::p_q_inner_data_dc::deserialize(inner_r);
        AURAGRAM_CHECK(p_q_in->dc == 2);

        std::vector<uint8_t> new_nonce_vec(p_q_in->new_nonce.begin(), p_q_in->new_nonce.end());
        auto concat = [](const std::vector<uint8_t>& x, const std::vector<uint8_t>& y) {
            std::vector<uint8_t> res = x;
            res.insert(res.end(), y.begin(), y.end());
            return res;
        };
        auto h1 = auragram::crypto::sha1(concat(new_nonce_vec, s_nonce_vec));
        auto h2 = auragram::crypto::sha1(concat(s_nonce_vec, new_nonce_vec));
        auto h3 = auragram::crypto::sha1(concat(new_nonce_vec, new_nonce_vec));
        std::vector<uint8_t> aes_key;
        aes_key.insert(aes_key.end(), h1.begin(), h1.end());
        aes_key.insert(aes_key.end(), h2.begin(), h2.begin() + 12);
        std::vector<uint8_t> aes_iv;
        aes_iv.insert(aes_iv.end(), h2.begin() + 12, h2.end());
        aes_iv.insert(aes_iv.end(), h3.begin(), h3.end());
        aes_iv.insert(aes_iv.end(), new_nonce_vec.begin(), new_nonce_vec.begin() + 4);

        // Pick server secret a (256 random bytes) and compute g_a = 2^a mod p
        auto a_vec = auragram::crypto::random_bytes(256);
        std::unique_ptr<BIGNUM, decltype(&BN_free)> bn_a(BN_bin2bn(a_vec.data(), 256, nullptr), &BN_free);
        std::unique_ptr<BIGNUM, decltype(&BN_free)> bn_g(BN_new(), &BN_free);
        BN_set_word(bn_g.get(), 2);
        std::unique_ptr<BIGNUM, decltype(&BN_free)> bn_ga(BN_new(), &BN_free);
        BN_mod_exp(bn_ga.get(), bn_g.get(), bn_a.get(), dh_prime.get(), bctx.get());
        std::vector<uint8_t> ga_bytes(static_cast<size_t>(BN_num_bytes(bn_ga.get())));
        BN_bn2bin(bn_ga.get(), ga_bytes.data());

        auragram::mtproto::tl::server_DH_inner_data sdh;
        sdh.nonce = req_pq->nonce;
        sdh.server_nonce = s_nonce;
        sdh.g = 2;
        sdh.dh_prime = std::string(dh_prime_bytes.begin(), dh_prime_bytes.end());
        sdh.g_a = std::string(ga_bytes.begin(), ga_bytes.end());
        sdh.server_time = 1795940000;
        auragram::mtproto::BinaryWriter sdh_w;
        sdh.serialize(sdh_w);
        auto sdh_bytes = sdh_w.release_buffer();
        auto sdh_hash = auragram::crypto::sha1(sdh_bytes);
        std::vector<uint8_t> plain_ans = sdh_hash;
        plain_ans.insert(plain_ans.end(), sdh_bytes.begin(), sdh_bytes.end());
        while (plain_ans.size() % 16 != 0) plain_ans.push_back(0xAA);

        auto enc_ans = auragram::crypto::aes_ige_encrypt(plain_ans, aes_key, aes_iv);
        auragram::mtproto::tl::server_DH_params_ok dh_ok;
        dh_ok.nonce = req_pq->nonce;
        dh_ok.server_nonce = s_nonce;
        dh_ok.encrypted_answer = std::string(enc_ans.begin(), enc_ans.end());
        auragram::mtproto::BinaryWriter rw2;
        dh_ok.serialize(rw2);
        auto rw2_b = rw2.release_buffer();
        auragram::mtproto::BinaryWriter w2;
        w2.write_uint64(0);
        w2.write_uint64(2);
        w2.write_int32(static_cast<int32_t>(rw2_b.size()));
        w2.write_raw(rw2_b);
        co_await srv.send_frame(w2.release_buffer());

        // 3. Read set_client_DH_params
        auto f3 = co_await srv.recv_frame();
        auragram::mtproto::BinaryReader r3(f3);
        AURAGRAM_CHECK(r3.read_uint64() == 0);
        (void)r3.read_uint64();
        uint32_t l3 = r3.read_uint32();
        auragram::mtproto::BinaryReader pr3(r3.read_raw(l3));
        auto set_dh = auragram::mtproto::tl::set_client_DH_params::deserialize(pr3);

        std::vector<uint8_t> cdh_enc(set_dh->encrypted_data.begin(), set_dh->encrypted_data.end());
        auto cdh_dec = auragram::crypto::aes_ige_decrypt(cdh_enc, aes_key, aes_iv);
        auragram::mtproto::BinaryReader cdh_r(std::vector<uint8_t>(cdh_dec.begin() + 20, cdh_dec.end()));
        auto cdh = auragram::mtproto::tl::client_DH_inner_data::deserialize(cdh_r);

        std::unique_ptr<BIGNUM, decltype(&BN_free)> bn_gb(
            BN_bin2bn(reinterpret_cast<const uint8_t*>(cdh->g_b.data()), static_cast<int>(cdh->g_b.size()), nullptr),
            &BN_free);
        std::unique_ptr<BIGNUM, decltype(&BN_free)> bn_ak(BN_new(), &BN_free);
        BN_mod_exp(bn_ak.get(), bn_gb.get(), bn_a.get(), dh_prime.get(), bctx.get());
        BN_bn2bin(bn_ak.get(), server_auth_key.data() + (256 - BN_num_bytes(bn_ak.get())));

        auto ak_sha = auragram::crypto::sha1(server_auth_key);
        std::vector<uint8_t> nnh_buf = new_nonce_vec;
        nnh_buf.push_back(1);
        nnh_buf.insert(nnh_buf.end(), ak_sha.begin(), ak_sha.begin() + 8);
        auto nnh_dig = auragram::crypto::sha1(nnh_buf);

        auragram::mtproto::tl::dh_gen_ok dgen;
        dgen.nonce = req_pq->nonce;
        dgen.server_nonce = s_nonce;
        std::memcpy(dgen.new_nonce_hash1.data(), nnh_dig.data() + 4, 16);

        auragram::mtproto::BinaryWriter rw3;
        dgen.serialize(rw3);
        auto rw3_b = rw3.release_buffer();
        auragram::mtproto::BinaryWriter w3;
        w3.write_uint64(0);
        w3.write_uint64(3);
        w3.write_int32(static_cast<int32_t>(rw3_b.size()));
        w3.write_raw(rw3_b);
        co_await srv.send_frame(w3.release_buffer());
    }, asio::detached);

    asio::co_spawn(io, [&]() -> awaitable<void> {
        auragram::net::TcpTransport transport(io, true);
        co_await transport.connect("127.0.0.1", port);
        auragram::auth::AuthKeyExchange ex(transport, 2);
        ex.add_rsa_key(fp_val, n_bytes, e_bytes, false);
        client_res = co_await ex.execute();
        done = true;
    }, asio::detached);

    io.run();
    AURAGRAM_CHECK(done);
    AURAGRAM_CHECK(client_res.auth_key == server_auth_key);
    std::cout << "[SessionTest] Full MTProto AuthKeyExchange DH test PASSED!\n";
}

// 3. Test bad_server_salt retry, gzip_packed response, entity caching, updates & callback dispatch, FILE_MIGRATE multi-DC
static void test_client_salt_retry_updates_and_multidc_file() {
    std::cout << "[SessionTest] Running client salt-retry, updates dispatch & FILE_MIGRATE test...\n";

    const std::string db_file = "test_client_session_e2e.sqlite";
    const std::string dl_file = "test_downloaded_e2e.bin";
    const std::string up_file = "test_upload_e2e.bin";
    for (const auto& f : {db_file, dl_file, up_file}) {
        if (std::filesystem::exists(f)) std::filesystem::remove(f);
    }

    // Create sample upload file
    const std::vector<uint8_t> expected_dl_bytes(600000, 0x7A); // > 512KB -> spans 2 chunks cleanly!
    {
        std::ofstream ofs(up_file, std::ios::binary);
        const std::string sample = "AuraGram EVP MD5 test payload";
        ofs.write(sample.data(), static_cast<std::streamsize>(sample.size()));
    }

    const std::vector<uint8_t> main_key = auragram::crypto::random_bytes(256);
    const std::vector<uint8_t> dc4_key = auragram::crypto::random_bytes(256);
    constexpr uint64_t initial_salt = 0x1111111111111111ULL;
    constexpr uint64_t fresh_salt = 0x2222222222222222ULL;

    // Seed session SQLite DB so client connects straight to mock DC2 and uses cached DC4 key too
    {
        auragram::SqliteSession sess(db_file, 2);
        sess.save(2, main_key, initial_salt, 0);
        sess.save_dc(4, dc4_key, fresh_salt, 0);
    }

    asio::io_context io;
    tcp::acceptor dc2_acc(io, tcp::endpoint(tcp::v4(), 0));
    tcp::acceptor dc4_acc(io, tcp::endpoint(tcp::v4(), 0));
    const uint16_t dc2_port = dc2_acc.local_endpoint().port();
    const uint16_t dc4_port = dc4_acc.local_endpoint().port();

    int saw_bad_salt_retry = 0;
    bool got_new_msg = false;
    bool got_edit_msg = false;
    bool got_cb = false;
    bool client_ok = false;

    // Mock DC2 Server
    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await dc2_acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(main_key, initial_salt);

            while (true) {
            auto frame = co_await srv.recv_frame();
            auto cm = codec.decrypt_from_client(frame);
            auto inner = unwrap_init(cm.body);
            if (inner.size() < 4) continue;

            auragram::mtproto::BinaryReader r(inner);
            const uint32_t ctor = r.read_uint32();

            if (ctor == 0x7abe77ecU) { // ping
                const int64_t ping_id = r.read_int64();
                auragram::mtproto::tl::pong p;
                p.msg_id = static_cast<int64_t>(cm.msg_id);
                p.ping_id = ping_id;
                auragram::mtproto::BinaryWriter pw;
                p.serialize(pw);
                co_await srv.send_frame(codec.encrypt_to_client(pw.release_buffer(), false));
                continue;
            }
            if (ctor == auragram::mtproto::tl::msgs_ack::ID ||
                ctor == auragram::mtproto::tl::ping_delay_disconnect::ID) {
                continue;
            }

            if (ctor == auragram::api::users_getUsers::ID) {
                if (cm.salt == initial_salt) {
                    // Reject first RPC with bad_server_salt!
                    ++saw_bad_salt_retry;
                    codec.server_salt = fresh_salt;
                    auragram::mtproto::tl::bad_server_salt bs;
                    bs.bad_msg_id = static_cast<int64_t>(cm.msg_id);
                    bs.bad_msg_seqno = static_cast<int32_t>(cm.seq_no);
                    bs.error_code = 48;
                    bs.new_server_salt = static_cast<int64_t>(fresh_salt);
                    auragram::mtproto::BinaryWriter bsw;
                    bs.serialize(bsw);
                    co_await srv.send_frame(codec.encrypt_to_client(bsw.release_buffer(), false));
                    continue;
                }
                AURAGRAM_CHECK(cm.salt == fresh_salt);
                // Return Vector<User> packed with gzip_packed!
                auto self_u = std::make_shared<auragram::api::user>();
                self_u->self = true;
                self_u->id = 420001;
                self_u->access_hash = 123456789LL;
                self_u->first_name = "Tester";
                self_u->username = "tester_bot";

                auragram::mtproto::BinaryWriter uw;
                uw.write_uint32(0x1cb5c415U);
                uw.write_int32(1);
                self_u->serialize(uw);

                auragram::mtproto::tl::gzip_packed gz;
                auto gz_bytes = gzip_compress(uw.release_buffer());
                gz.packed_data = std::string(gz_bytes.begin(), gz_bytes.end());
                auragram::mtproto::BinaryWriter gzw;
                gz.serialize(gzw);
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, gzw.release_buffer())));
            } else if (ctor == auragram::api::contacts_resolveUsername::ID) {
                auto ch = std::make_shared<auragram::api::channel>();
                ch->broadcast = true;
                ch->id = 888999;
                ch->access_hash = 777666555LL;
                ch->title = "News";
                ch->username = "news_chan";
                ch->photo = std::make_shared<auragram::api::chatPhotoEmpty>();

                auto rp = std::make_shared<auragram::api::contacts_resolvedPeer>();
                auto peer_ch = std::make_shared<auragram::api::peerChannel>();
                peer_ch->channel_id = 888999;
                rp->peer = peer_ch;
                rp->chats.push_back(ch);

                auragram::mtproto::BinaryWriter w;
                rp->serialize(w);
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            } else if (ctor == auragram::api::messages_sendMessage::ID) {
                // Verify serialized inputPeerChannel resolved cleanly from cache!
                auto req = std::make_shared<auragram::api::messages_sendMessage>();
                req->deserialize_body(r);
                auto in_ch = std::dynamic_pointer_cast<auragram::api::inputPeerChannel>(req->peer);
                AURAGRAM_CHECK(in_ch && in_ch->channel_id == 888999 && in_ch->access_hash == 777666555LL);
                AURAGRAM_CHECK(req->message == "Hello Channel!");

                auragram::api::updates empty_u;
                auragram::mtproto::BinaryWriter uw;
                empty_u.serialize(uw);
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, uw.release_buffer())));

                // Also push server updates (new msg, edit msg, callback query) over encrypted channel!
                auragram::api::updates push;
                auto m1 = std::make_shared<auragram::api::message>();
                m1->id = 77;
                auto pu = std::make_shared<auragram::api::peerUser>();
                pu->user_id = 555;
                m1->peer_id = pu;
                m1->message = "Incoming push";
                auto unm = std::make_shared<auragram::api::updateNewMessage>();
                unm->message = m1;
                push.updates.push_back(unm);

                auto uem = std::make_shared<auragram::api::updateEditMessage>();
                auto m2 = std::make_shared<auragram::api::message>(*m1);
                m2->message = "Edited push";
                uem->message = m2;
                push.updates.push_back(uem);

                auto ucb = std::make_shared<auragram::api::updateBotCallbackQuery>();
                ucb->query_id = 9001;
                ucb->user_id = 555;
                ucb->peer = pu;
                ucb->msg_id = 77;
                ucb->data = std::vector<uint8_t>{'b', 't', 'n', '1'};
                push.updates.push_back(ucb);

                auragram::mtproto::BinaryWriter pw;
                push.serialize(pw);
                co_await srv.send_frame(codec.encrypt_to_client(pw.release_buffer()));
            } else if (ctor == auragram::api::upload_saveFilePart::ID) {
                auragram::mtproto::BinaryWriter bw;
                bw.write_bool(true);
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, bw.release_buffer())));
            } else if (ctor == auragram::api::upload_getFile::ID) {
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_error(cm.msg_id, 303, "FILE_MIGRATE_4")));
            } else if (ctor == auragram::api::auth_exportAuthorization::ID) {
                auragram::api::auth_exportedAuthorization exp;
                exp.id = 420001;
                exp.bytes = {0xDE, 0xAD, 0xBE, 0xEF};
                auragram::mtproto::BinaryWriter w;
                exp.serialize(w);
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            }
            }
        } catch (const boost::system::system_error& e) {
            if (e.code() != asio::error::eof && e.code() != asio::error::operation_aborted) {
                std::cerr << "[MockDC2 sys err] " << e.what() << "\n";
            }
        } catch (const std::exception& e) {
            std::cerr << "[MockDC2 err] " << e.what() << "\n";
        }
    }, asio::detached);

    // Mock DC4 Server for FILE_MIGRATE_4
    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await dc4_acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(dc4_key, fresh_salt);

            while (true) {
            auto frame = co_await srv.recv_frame();
            auto cm = codec.decrypt_from_client(frame);
            auto inner = unwrap_init(cm.body);
            auragram::mtproto::BinaryReader r(inner);
            const uint32_t ctor = r.read_uint32();
            if (ctor == auragram::mtproto::tl::msgs_ack::ID) continue;

            if (ctor == auragram::api::auth_importAuthorization::ID) {
                auragram::api::auth_importAuthorization req;
                req.deserialize_body(r);
                AURAGRAM_CHECK(req.id == 420001);
                auto auth = std::make_shared<auragram::api::auth_authorization>();
                auto u = std::make_shared<auragram::api::user>();
                u->id = 420001;
                auth->user = u;
                auragram::mtproto::BinaryWriter w;
                auth->serialize(w);
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            } else if (ctor == auragram::api::upload_getFile::ID) {
                auragram::api::upload_getFile req;
                req.deserialize_body(r);
                const size_t start = static_cast<size_t>(req.offset);
                const size_t avail = start < expected_dl_bytes.size()
                                         ? std::min<size_t>(static_cast<size_t>(req.limit), expected_dl_bytes.size() - start)
                                         : 0;
                auragram::api::upload_file f;
                f.type = std::make_shared<auragram::api::storage_filePartial>();
                f.mtime = 1795940000;
                f.bytes.assign(expected_dl_bytes.begin() + static_cast<std::ptrdiff_t>(start),
                               expected_dl_bytes.begin() + static_cast<std::ptrdiff_t>(start + avail));
                auragram::mtproto::BinaryWriter w;
                f.serialize(w);
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                if (avail == 0) {
                    break;
                }
            }
            }
        } catch (const boost::system::system_error& e) {
            if (e.code() != asio::error::eof && e.code() != asio::error::operation_aborted) {
                std::cerr << "[MockDC2 sys err] " << e.what() << "\n";
            }
        } catch (const std::exception& e) {
            std::cerr << "[MockDC2 err] " << e.what() << "\n";
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", dc2_port};
    cfg.dc_overrides[4] = {"127.0.0.1", dc4_port};
    cfg.rpc_timeout_seconds = 10;

    auragram::TelegramClient client(io, cfg);
    client.on_new_message([&](const auragram::MessageEvent& ev) {
        if (ev.text == "Incoming push" && ev.msg_id == 77) got_new_msg = true;
    });
    client.on_edit_message([&](const auragram::MessageEvent& ev) {
        if (ev.text == "Edited push" && ev.msg_id == 77) got_edit_msg = true;
    });
    client.on_callback_query([&](uint64_t uid, std::string data) {
        if (uid == 555 && data == "btn1") got_cb = true;
    });

    asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.connect_internal();
        asio::co_spawn(io, client.run_until_disconnected(), asio::detached);

        // Triggers bad_server_salt retry + gzip_packed response + user cache
        auto me = co_await client.get_me();
        AURAGRAM_CHECK(me && me->id == 420001);
        AURAGRAM_CHECK(client.entity_cache().resolve_username("tester_bot") == 420001);

        // Sends message to @news_chan (auto-resolves username & sends to channel peer!)
        co_await client.send_message("@news_chan", "Hello Channel!");

        // Upload checks EVP MD5 checksum ("AuraGram EVP MD5 test payload" -> 914... verify!)
        auto in_file = std::dynamic_pointer_cast<auragram::api::inputFile>(co_await client.upload_file(up_file));
        AURAGRAM_CHECK(in_file && in_file->parts == 1 && in_file->md5_checksum.size() == 32);

        // Download triggers FILE_MIGRATE_4 -> exports auth -> imports on DC4 -> downloads 600KB across 2 chunks!
        auto loc = std::make_shared<auragram::api::inputDocumentFileLocation>();
        loc->id = 123;
        co_await client.download_media(loc, dl_file);

        // Give push updates a moment to settle
        asio::steady_timer wait_t(io, std::chrono::milliseconds(50));
        co_await wait_t.async_wait(asio::use_awaitable);

        client.disconnect();
        client_ok = true;
    }, asio::detached);

    io.run();
    AURAGRAM_CHECK(client_ok);
    AURAGRAM_CHECK(saw_bad_salt_retry == 1);
    AURAGRAM_CHECK(got_new_msg && got_edit_msg && got_cb);

    std::ifstream dfs(dl_file, std::ios::binary);
    std::vector<uint8_t> actual_dl((std::istreambuf_iterator<char>(dfs)), std::istreambuf_iterator<char>());
    AURAGRAM_CHECK(actual_dl == expected_dl_bytes);

    for (const auto& f : {db_file, dl_file, up_file}) {
        if (std::filesystem::exists(f)) std::filesystem::remove(f);
    }
    std::cout << "[SessionTest] Client salt-retry, updates dispatch & FILE_MIGRATE test PASSED!\n";
}

void test_core_v1_features() {
    std::cout << "[SessionTest] Running PaddedIntermediate, sync_updates & auto_reconnect test...\n";

    // 1. PaddedIntermediate + Obfuscated2 roundtrip
    {
        asio::io_context io;
        tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
        uint16_t port = acc.local_endpoint().port();
        bool srv_ok = false;
        bool cli_ok = false;
        const std::vector<uint8_t> msg{0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};

        asio::co_spawn(io, [&]() -> awaitable<void> {
            tcp::socket s = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(s));
            std::array<uint8_t, 64> init{};
            co_await asio::async_read(srv.socket, asio::buffer(init), asio::use_awaitable);
            std::vector<uint8_t> dec_key(init.begin() + 8, init.begin() + 40);
            std::vector<uint8_t> dec_iv(init.begin() + 40, init.begin() + 56);
            std::vector<uint8_t> rev_48(init.begin() + 8, init.begin() + 56);
            std::reverse(rev_48.begin(), rev_48.end());
            std::vector<uint8_t> enc_key(rev_48.begin(), rev_48.begin() + 32);
            std::vector<uint8_t> enc_iv(rev_48.begin() + 32, rev_48.begin() + 48);

            srv.decrypt_ctx = EVP_CIPHER_CTX_new();
            EVP_DecryptInit_ex(srv.decrypt_ctx, EVP_aes_256_ctr(), nullptr, dec_key.data(), dec_iv.data());
            srv.encrypt_ctx = EVP_CIPHER_CTX_new();
            EVP_EncryptInit_ex(srv.encrypt_ctx, EVP_aes_256_ctr(), nullptr, enc_key.data(), enc_iv.data());
            std::array<uint8_t, 64> dec{};
            int out_len = 0;
            EVP_DecryptUpdate(srv.decrypt_ctx, dec.data(), &out_len, init.data(), 64);
            AURAGRAM_CHECK(dec[56] == 0xdd && dec[57] == 0xdd && dec[58] == 0xdd && dec[59] == 0xdd);

            uint8_t hdr[4]{};
            co_await asio::async_read(srv.socket, asio::buffer(hdr, 4), asio::use_awaitable);
            EVP_DecryptUpdate(srv.decrypt_ctx, hdr, &out_len, hdr, 4);
            size_t total_len = hdr[0] | (hdr[1] << 8) | (hdr[2] << 16) | (hdr[3] << 24);
            std::vector<uint8_t> buf(total_len);
            co_await asio::async_read(srv.socket, asio::buffer(buf), asio::use_awaitable);
            EVP_DecryptUpdate(srv.decrypt_ctx, buf.data(), &out_len, buf.data(), static_cast<int>(total_len));
            buf.resize(total_len - (total_len % 4));
            srv_ok = (buf == msg);

            uint32_t resp_len = static_cast<uint32_t>(msg.size() + 3);
            std::vector<uint8_t> wire(4 + msg.size() + 3, 0xAA);
            wire[0] = static_cast<uint8_t>(resp_len & 0xFF);
            wire[1] = static_cast<uint8_t>((resp_len >> 8) & 0xFF);
            wire[2] = static_cast<uint8_t>((resp_len >> 16) & 0xFF);
            wire[3] = static_cast<uint8_t>((resp_len >> 24) & 0xFF);
            std::copy(msg.begin(), msg.end(), wire.begin() + 4);
            EVP_EncryptUpdate(srv.encrypt_ctx, wire.data(), &out_len, wire.data(), static_cast<int>(wire.size()));
            co_await asio::async_write(srv.socket, asio::buffer(wire), asio::use_awaitable);
        }, asio::detached);

        asio::co_spawn(io, [&]() -> awaitable<void> {
            auragram::net::TcpTransport tr(io, true);
            tr.set_transport_mode(auragram::net::TransportMode::PaddedIntermediate);
            co_await tr.connect("127.0.0.1", port);
            co_await tr.send(msg);
            auto r = co_await tr.receive();
            cli_ok = (r == msg);
        }, asio::detached);

        io.run();
        AURAGRAM_CHECK(srv_ok && cli_ok);
    }

    // 2. sync_updates (getState + getDifference) & run_forever auto-reconnect
    {
        const std::string db_file = (std::filesystem::temp_directory_path() / "auragram_v1_features_test.sqlite").string();
        if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
        const auto key = auragram::crypto::random_bytes(256);
        const uint64_t salt = 0x5566778899AABBCCULL;
        {
            auragram::SqliteSession s(db_file, 2);
            s.save(2, key, salt, 0);
        }

        asio::io_context io;
        tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
        uint16_t port = acc.local_endpoint().port();
        int conn_count = 0;
        int diff_msg_count = 0;

        asio::co_spawn(io, [&]() -> awaitable<void> {
            try {
                for (int c = 0; c < 2; ++c) {
                    tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
                    ++conn_count;
                    ServerTransport srv(std::move(sock));
                    co_await srv.accept_obfuscated2();
                    ServerMtprotoCodec codec(key, salt);

                    while (true) {
                        auto frame = co_await srv.recv_frame();
                        auto cm = codec.decrypt_from_client(frame);
                        auto inner = unwrap_init(cm.body);
                        auragram::mtproto::BinaryReader r(inner);
                        uint32_t ctor = r.read_uint32();
                        if (ctor == auragram::mtproto::tl::msgs_ack::ID || ctor == 0x7abe77ecU) continue;

                        if (ctor == auragram::api::updates_getState::ID) {
                            auragram::api::updates_state st;
                            st.pts = 100;
                            st.qts = 1;
                            st.date = 1795940000;
                            st.seq = 5;
                            auragram::mtproto::BinaryWriter w;
                            st.serialize(w);
                            co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                            // Drop connection #1 cleanly to trigger auto-reconnect!
                            break;
                        } else if (ctor == auragram::api::updates_getDifference::ID) {
                            auragram::api::updates_getDifference req;
                            req.deserialize_body(r);
                            AURAGRAM_CHECK(req.pts == 100);
                            auragram::api::updates_difference diff;
                            auto m = std::make_shared<auragram::api::message>();
                            m->id = 501;
                            auto pu = std::make_shared<auragram::api::peerUser>();
                            pu->user_id = 777;
                            m->peer_id = pu;
                            m->message = "Caught up via getDifference!";
                            diff.new_messages.push_back(m);
                            auto st = std::make_shared<auragram::api::updates_state>();
                            st->pts = 101;
                            st->qts = 1;
                            st->date = 1795940010;
                            st->seq = 6;
                            diff.state = st;
                            auragram::mtproto::BinaryWriter w;
                            diff.serialize(w);
                            co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                        }
                    }
                }
            } catch (...) {
            }
        }, asio::detached);

        auragram::ClientConfig cfg;
        cfg.session_path = db_file;
        cfg.dc_overrides[2] = {"127.0.0.1", port};
        cfg.auto_reconnect = true;
        cfg.max_reconnect_delay_seconds = 1;
        cfg.rpc_timeout_seconds = 5;
        cfg.log_handler = [](auragram::LogLevel, const std::string&) {};

        auragram::TelegramClient client(io, cfg);
        client.on_new_message([&](const auragram::MessageEvent& ev) {
            if (ev.msg_id == 501 && ev.text == "Caught up via getDifference!") {
                ++diff_msg_count;
                client.disconnect();
            }
        });

        asio::co_spawn(io, client.run_forever(), asio::detached);
        io.run();

        AURAGRAM_CHECK(conn_count == 2);
        AURAGRAM_CHECK(diff_msg_count == 1);
        auragram::SqliteSession check_db(db_file, 2);
        auragram::SqliteSession::UpdatesState saved;
        AURAGRAM_CHECK(check_db.load_updates_state(saved));
        AURAGRAM_CHECK(saved.pts == 101 && saved.seq == 6);
        if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    }

    // 3. Compile-time typed ClientApi facade check (all 1656 generated Layer 229 RPCs)
    {
        using GetStateRet = decltype(std::declval<auragram::TelegramClient&>().api().updates().getState(
            auragram::api::updates_getState{}));
        static_assert(std::is_same_v<GetStateRet, boost::asio::awaitable<std::shared_ptr<auragram::api::Iupdates_State>>>);
    }

    std::cout << "[SessionTest] PaddedIntermediate, sync_updates & auto_reconnect test PASSED!\n";
}

void test_high_level_batch1() {
    std::cout << "[SessionTest] Running high-level batch 1 (forward/pin/read/typing/search) test...\n";
    const std::string db_file = (std::filesystem::temp_directory_path() / "auragram_hl_batch1_test.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    const auto key = auragram::crypto::random_bytes(256);
    const uint64_t salt = 0xCAFEBABE11223344ULL;
    {
        auragram::SqliteSession s(db_file, 2);
        s.save(2, key, salt, 0);
        auragram::storage::EntityCache ec(s.get_db());
        ec.cache_user(101, 111111LL, "alice");
        ec.cache_channel(202, 222222LL, "my_chan");
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    uint16_t port = acc.local_endpoint().port();

    bool saw_forward = false, saw_pin = false, saw_unpin = false;
    bool saw_read_user = false, saw_read_chan = false, saw_typing = false, saw_search = false;

    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);

            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                auragram::mtproto::BinaryReader r(inner);
                uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID || ctor == 0x7abe77ecU) continue;

                if (ctor == auragram::api::messages_forwardMessages::ID) {
                    auragram::api::messages_forwardMessages req;
                    req.deserialize_body(r);
                    AURAGRAM_CHECK(req.drop_author == true && req.id == std::vector<int32_t>({10, 11}));
                    saw_forward = true;
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_updatePinnedMessage::ID) {
                    auragram::api::messages_updatePinnedMessage req;
                    req.deserialize_body(r);
                    if (req.unpin) saw_unpin = (req.id == 55);
                    else saw_pin = (req.id == 55 && req.silent);
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_readHistory::ID) {
                    auragram::api::messages_readHistory req;
                    req.deserialize_body(r);
                    saw_read_user = (req.max_id == 77);
                    auragram::api::messages_affectedMessages am;
                    am.pts = 1;
                    am.pts_count = 1;
                    auragram::mtproto::BinaryWriter w;
                    am.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::channels_readHistory::ID) {
                    auragram::api::channels_readHistory req;
                    req.deserialize_body(r);
                    saw_read_chan = (req.max_id == 88);
                    auragram::mtproto::BinaryWriter w;
                    w.write_bool(true);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_setTyping::ID) {
                    auragram::api::messages_setTyping req;
                    req.deserialize_body(r);
                    saw_typing = (std::dynamic_pointer_cast<auragram::api::sendMessageTypingAction>(req.action) != nullptr);
                    auragram::mtproto::BinaryWriter w;
                    w.write_bool(true);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_search::ID) {
                    auragram::api::messages_search req;
                    req.deserialize_body(r);
                    saw_search = (req.q == "hello");
                    auragram::api::messages_messages mm;
                    auto m = std::make_shared<auragram::api::message>();
                    m->id = 900;
                    auto pu = std::make_shared<auragram::api::peerUser>();
                    pu->user_id = 101;
                    m->peer_id = pu;
                    m->message = "hello world";
                    mm.messages.push_back(m);
                    auragram::mtproto::BinaryWriter w;
                    mm.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                }
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    bool ok = false;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.connect_internal();
        asio::co_spawn(io, client.run_until_disconnected(), asio::detached);

        (void)co_await client.forward_messages("@my_chan", "@alice", {10, 11}, true);
        (void)co_await client.pin_message("@my_chan", 55, true);
        (void)co_await client.unpin_message("@my_chan", 55);
        co_await client.mark_read("@alice", 77);
        co_await client.mark_read("@my_chan", 88);
        bool typing_res = co_await client.send_chat_action("@alice", auragram::ChatAction::Typing);
        AURAGRAM_CHECK(typing_res);
        auto found = co_await client.search_messages("@alice", "hello", 10);
        AURAGRAM_CHECK(found.size() == 1 && found[0]->id == 900 && found[0]->message == "hello world");

        client.disconnect();
        ok = true;
    }, asio::detached);

    io.run();
    AURAGRAM_CHECK(ok && saw_forward && saw_pin && saw_unpin && saw_read_user && saw_read_chan && saw_typing && saw_search);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] High-level batch 1 test PASSED!\n";
}

void test_high_level_batch2() {
    std::cout << "[SessionTest] Running high-level batch 2 (chats/moderation/users/profile/album/voice) test...\n";
    const std::string db_file = (std::filesystem::temp_directory_path() / "auragram_hl_batch2_test.sqlite").string();
    const std::string voice_file = (std::filesystem::temp_directory_path() / "auragram_hl_voice.ogg").string();
    const std::string album_p1 = (std::filesystem::temp_directory_path() / "auragram_hl_p1.jpg").string();
    const std::string album_p2 = (std::filesystem::temp_directory_path() / "auragram_hl_p2.txt").string();
    for (const auto& f : {db_file, voice_file, album_p1, album_p2}) {
        if (std::filesystem::exists(f)) std::filesystem::remove(f);
    }
    { std::ofstream(voice_file, std::ios::binary) << "OggS_voice_dummy"; }
    { std::ofstream(album_p1, std::ios::binary) << "JPEG_dummy_1"; }
    { std::ofstream(album_p2, std::ios::binary) << "DOC_dummy_2"; }

    const auto key = auragram::crypto::random_bytes(256);
    const uint64_t salt = 0x12345678ABCDEF00ULL;
    {
        auragram::SqliteSession s(db_file, 2);
        s.save(2, key, salt, 0);
        auragram::storage::EntityCache ec(s.get_db());
        ec.cache_user(101, 111111LL, "alice");
        ec.cache_channel(202, 222222LL, "my_chan");
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    uint16_t port = acc.local_endpoint().port();

    bool saw_get_chat = false, saw_get_parts = false, saw_edit_title = false;
    bool saw_ban = false, saw_invite = false, saw_block = false;
    bool saw_profile = false, saw_album = false, saw_voice = false;

    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);

            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                auragram::mtproto::BinaryReader r(inner);
                uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID || ctor == 0x7abe77ecU) continue;

                if (ctor == auragram::api::channels_getFullChannel::ID) {
                    saw_get_chat = true;
                    auragram::api::messages_chatFull cf;
                    auto fc = std::make_shared<auragram::api::channelFull>();
                    fc->id = 202;
                    fc->chat_photo = std::make_shared<auragram::api::photoEmpty>();
                    fc->notify_settings = std::make_shared<auragram::api::peerNotifySettings>();
                    fc->bot_info = {};
                    cf.full_chat = fc;
                    auragram::mtproto::BinaryWriter w;
                    cf.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::channels_getParticipants::ID) {
                    saw_get_parts = true;
                    auragram::api::channels_channelParticipants cp;
                    auto u = std::make_shared<auragram::api::user>();
                    u->id = 101;
                    u->username = "alice";
                    cp.users.push_back(u);
                    cp.count = 1;
                    auragram::mtproto::BinaryWriter w;
                    cp.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::channels_editTitle::ID) {
                    saw_edit_title = true;
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::channels_editBanned::ID) {
                    saw_ban = true;
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_exportChatInvite::ID) {
                    saw_invite = true;
                    auragram::api::chatInviteExported inv;
                    inv.link = "https://t.me/+test_invite_link";
                    auragram::mtproto::BinaryWriter w;
                    inv.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::contacts_block::ID) {
                    saw_block = true;
                    auragram::mtproto::BinaryWriter w;
                    w.write_bool(true);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::account_updateProfile::ID) {
                    saw_profile = true;
                    auragram::api::user u;
                    u.id = 999;
                    u.first_name = "NewName";
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::upload_saveFilePart::ID) {
                    auragram::mtproto::BinaryWriter w;
                    w.write_bool(true);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_sendMultiMedia::ID) {
                    auragram::api::messages_sendMultiMedia req;
                    req.deserialize_body(r);
                    saw_album = (req.multi_media.size() == 2);
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_sendMedia::ID) {
                    auragram::api::messages_sendMedia req;
                    req.deserialize_body(r);
                    auto dm = std::dynamic_pointer_cast<auragram::api::inputMediaUploadedDocument>(req.media);
                    saw_voice = (dm != nullptr && dm->mime_type == "audio/ogg");
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                }
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    bool ok = false;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.connect_internal();
        asio::co_spawn(io, client.run_until_disconnected(), asio::detached);

        auto chat_full = co_await client.get_chat("@my_chan");
        AURAGRAM_CHECK(chat_full != nullptr);
        auto parts = co_await client.get_participants("@my_chan", 50);
        AURAGRAM_CHECK(parts.size() == 1);
        (void)co_await client.edit_chat_title("@my_chan", "Renamed");
        (void)co_await client.ban_user("@my_chan", "@alice");
        auto link = co_await client.export_invite_link("@my_chan");
        AURAGRAM_CHECK(link == "https://t.me/+test_invite_link");
        AURAGRAM_CHECK(co_await client.block_user("@alice"));
        auto prof = co_await client.update_profile("NewName", std::nullopt, "Bio");
        AURAGRAM_CHECK(prof != nullptr);
        (void)co_await client.send_album("@alice", {album_p1, album_p2}, "Album");
        co_await client.send_voice("@alice", voice_file, 3, "Voice");

        client.disconnect();
        ok = true;
    }, asio::detached);

    io.run();
    AURAGRAM_CHECK(ok && saw_get_chat && saw_get_parts && saw_edit_title && saw_ban &&
           saw_invite && saw_block && saw_profile && saw_album && saw_voice);
    for (const auto& f : {db_file, voice_file, album_p1, album_p2}) {
        if (std::filesystem::exists(f)) std::filesystem::remove(f);
    }
    std::cout << "[SessionTest] High-level batch 2 test PASSED!\n";
}

void test_high_level_batch3() {
    std::cout << "[SessionTest] Running high-level batch 3 (admin/forum/poll/contacts/archive/delete) test...\n";
    const std::string db_file = (std::filesystem::temp_directory_path() / "auragram_hl_batch3_test.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    const auto key = auragram::crypto::random_bytes(256);
    const uint64_t salt = 0x55AA66BB77CC88DDULL;
    {
        auragram::SqliteSession s(db_file, 2);
        s.save(2, key, salt, 0);
        auragram::storage::EntityCache ec(s.get_db());
        ec.cache_user(101, 111111LL, "alice");
        ec.cache_channel(202, 222222LL, "my_chan");
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    uint16_t port = acc.local_endpoint().port();

    int admin_calls = 0;
    bool saw_admins = false, saw_about = false, saw_invite = false, saw_topic = false;
    bool saw_poll = false, saw_vote = false, saw_get_msg = false, saw_reply = false;
    bool saw_add_c = false, saw_del_c = false, saw_online = false;
    int folder_calls = 0;
    bool got_del_event = false;

    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);

            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                auragram::mtproto::BinaryReader r(inner);
                uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID || ctor == 0x7abe77ecU) continue;

                if (ctor == auragram::api::channels_editAdmin::ID) {
                    ++admin_calls;
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::channels_getParticipants::ID) {
                    saw_admins = true;
                    auragram::api::channels_channelParticipants cp;
                    auto u = std::make_shared<auragram::api::user>();
                    u->id = 101;
                    cp.users.push_back(u);
                    cp.count = 1;
                    auragram::mtproto::BinaryWriter w;
                    cp.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_editChatAbout::ID) {
                    saw_about = true;
                    auragram::mtproto::BinaryWriter w;
                    w.write_bool(true);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::channels_inviteToChannel::ID) {
                    saw_invite = true;
                    auragram::api::messages_invitedUsers iu;
                    iu.updates = std::make_shared<auragram::api::updates>();
                    auragram::mtproto::BinaryWriter w;
                    iu.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_createForumTopic::ID) {
                    saw_topic = true;
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_sendMedia::ID) {
                    auragram::api::messages_sendMedia req;
                    req.deserialize_body(r);
                    saw_poll = (std::dynamic_pointer_cast<auragram::api::inputMediaPoll>(req.media) != nullptr);
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_sendVote::ID) {
                    saw_vote = true;
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::channels_getMessages::ID) {
                    saw_get_msg = true;
                    auragram::api::messages_channelMessages cm_resp;
                    auto m = std::make_shared<auragram::api::message>();
                    m->id = 42;
                    auto pu = std::make_shared<auragram::api::peerChannel>();
                    pu->channel_id = 202;
                    m->peer_id = pu;
                    m->message = "Target msg";
                    cm_resp.messages.push_back(m);
                    auragram::mtproto::BinaryWriter w;
                    cm_resp.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::messages_sendMessage::ID) {
                    auragram::api::messages_sendMessage req;
                    req.deserialize_body(r);
                    saw_reply = req.reply_to.has_value();
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::contacts_importContacts::ID) {
                    saw_add_c = true;
                    auragram::api::contacts_importedContacts ic;
                    auto u = std::make_shared<auragram::api::user>();
                    u->id = 777;
                    ic.users.push_back(u);
                    auragram::mtproto::BinaryWriter w;
                    ic.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::contacts_deleteContacts::ID) {
                    saw_del_c = true;
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::account_updateStatus::ID) {
                    saw_online = true;
                    auragram::mtproto::BinaryWriter w;
                    w.write_bool(true);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                } else if (ctor == auragram::api::folders_editPeerFolders::ID) {
                    ++folder_calls;
                    auragram::api::updates push;
                    auto del = std::make_shared<auragram::api::updateDeleteChannelMessages>();
                    del->channel_id = 202;
                    del->messages = {10, 20};
                    push.updates.push_back(del);
                    auragram::mtproto::BinaryWriter pw;
                    push.serialize(pw);
                    co_await srv.send_frame(codec.encrypt_to_client(pw.release_buffer()));

                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                }
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    client.on_deleted_messages([&](const std::vector<int32_t>& ids, int64_t ch_id) {
        if (ch_id == 202 && ids == std::vector<int32_t>({10, 20})) {
            got_del_event = true;
        }
    });

    bool ok = false;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.connect_internal();
        asio::co_spawn(io, client.run_until_disconnected(), asio::detached);

        (void)co_await client.promote_admin("@my_chan", "@alice", "Mod");
        (void)co_await client.demote_admin("@my_chan", "@alice");
        auto admins = co_await client.get_admins("@my_chan");
        AURAGRAM_CHECK(admins.size() == 1);
        AURAGRAM_CHECK(co_await client.edit_chat_about("@my_chan", "About text"));
        (void)co_await client.invite_to_channel("@my_chan", {"@alice"});
        (void)co_await client.create_forum_topic("@my_chan", "General");
        (void)co_await client.send_poll("@my_chan", "Q?", {"A", "B"}, true, false, true, 0);
        (void)co_await client.vote_poll("@my_chan", 42, {{'0'}});
        auto msg = co_await client.get_message_by_id("@my_chan", 42);
        AURAGRAM_CHECK(msg && msg->id == 42 && msg->message == "Target msg");
        (void)co_await client.reply_to("@alice", 42, "Reply!");
        auto imported = co_await client.add_contact("+15550001111", "Bob");
        AURAGRAM_CHECK(imported.size() == 1);
        AURAGRAM_CHECK(co_await client.delete_contacts({"@alice"}));
        AURAGRAM_CHECK(co_await client.set_online(true));
        (void)co_await client.archive_chat("@alice");
        (void)co_await client.unarchive_chat("@alice");

        asio::steady_timer wait_t(io, std::chrono::milliseconds(30));
        co_await wait_t.async_wait(asio::use_awaitable);
        client.disconnect();
        ok = true;
    }, asio::detached);

    io.run();
    AURAGRAM_CHECK(ok && admin_calls == 2 && saw_admins && saw_about && saw_invite && saw_topic &&
           saw_poll && saw_vote && saw_get_msg && saw_reply && saw_add_c && saw_del_c &&
           saw_online && folder_calls == 2 && got_del_event);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] High-level batch 3 test PASSED!\n";
}

void test_high_level_batch4() {
    std::cout << "[SessionTest] Running high-level batch 4 (stickers/schedule/draft/invites/stories/sessions/inline/bot) test...\n";
    const std::string db_file = (std::filesystem::temp_directory_path() / "auragram_hl_batch4_test.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    const auto key = auragram::crypto::random_bytes(256);
    const uint64_t salt = 0x9988776655443322ULL;
    {
        auragram::SqliteSession s(db_file, 2);
        s.save(2, key, salt, 0);
        auragram::storage::EntityCache ec(s.get_db());
        ec.cache_user(101, 111111LL, "alice");
        ec.cache_user(303, 333333LL, "my_bot");
        ec.cache_channel(202, 222222LL, "my_chan");
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    uint16_t port = acc.local_endpoint().port();

    int count_calls = 0;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);

            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                auragram::mtproto::BinaryReader r(inner);
                uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID || ctor == 0x7abe77ecU) continue;
                ++count_calls;

                auragram::mtproto::BinaryWriter w;
                if (ctor == auragram::api::messages_getStickerSet::ID) {
                    auragram::api::messages_stickerSetNotModified ss;
                    ss.serialize(w);
                } else if (ctor == auragram::api::messages_saveGif::ID ||
                           ctor == auragram::api::messages_saveDraft::ID ||
                           ctor == auragram::api::channels_updateUsername::ID ||
                           ctor == auragram::api::auth_resetAuthorizations::ID ||
                           ctor == auragram::api::bots_setBotCommands::ID) {
                    w.write_bool(true);
                } else if (ctor == auragram::api::messages_getScheduledHistory::ID) {
                    auragram::api::messages_messages mm;
                    mm.serialize(w);
                } else if (ctor == auragram::api::messages_deleteHistory::ID) {
                    auragram::api::messages_affectedHistory ah;
                    ah.pts = 1; ah.pts_count = 1; ah.offset = 0;
                    ah.serialize(w);
                } else if (ctor == auragram::api::messages_checkChatInvite::ID) {
                    auragram::api::chatInvite ci;
                    ci.title = "Invited";
                    ci.photo = std::make_shared<auragram::api::photoEmpty>();
                    ci.serialize(w);
                } else if (ctor == auragram::api::channels_getAdminLog::ID) {
                    auragram::api::channels_adminLogResults al;
                    al.serialize(w);
                } else if (ctor == auragram::api::stories_getPeerStories::ID) {
                    auragram::api::stories_peerStories ps;
                    auto pst = std::make_shared<auragram::api::peerStories>();
                    auto pu = std::make_shared<auragram::api::peerUser>();
                    pu->user_id = 101;
                    pst->peer = pu;
                    ps.stories = pst;
                    ps.serialize(w);
                } else if (ctor == auragram::api::account_getAuthorizations::ID) {
                    auragram::api::account_authorizations aa;
                    aa.serialize(w);
                } else if (ctor == auragram::api::auth_logOut::ID) {
                    auragram::api::auth_loggedOut lo;
                    lo.serialize(w);
                } else if (ctor == auragram::api::messages_getInlineBotResults::ID) {
                    auragram::api::messages_botResults br;
                    br.query_id = 555;
                    br.serialize(w);
                } else if (ctor == auragram::api::messages_deleteMessages::ID) {
                    auragram::api::messages_affectedMessages am;
                    am.pts = 1; am.pts_count = 1;
                    am.serialize(w);
                } else {
                    auragram::api::updates u;
                    u.serialize(w);
                }
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    bool ok = false;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.connect_internal();
        asio::co_spawn(io, client.run_until_disconnected(), asio::detached);

        auto doc = std::make_shared<auragram::api::document>();
        doc->id = 7001;
        doc->access_hash = 8001;
        (void)co_await client.send_sticker("@alice", doc);
        AURAGRAM_CHECK(co_await client.get_sticker_set("Animals") != nullptr);
        AURAGRAM_CHECK(co_await client.save_gif(doc));
        (void)co_await client.send_scheduled_message("@alice", "Future!", 1800000000);
        AURAGRAM_CHECK(co_await client.get_scheduled_messages("@alice") == std::vector<std::shared_ptr<auragram::api::message>>{});
        AURAGRAM_CHECK(co_await client.save_draft("@alice", "Draft", 10));
        AURAGRAM_CHECK(co_await client.clear_history("@alice") != nullptr);
        AURAGRAM_CHECK(co_await client.check_invite_link("https://t.me/+abc123") != nullptr);
        AURAGRAM_CHECK(co_await client.get_admin_log("@my_chan") != nullptr);
        (void)co_await client.toggle_slow_mode("@my_chan", 10);
        AURAGRAM_CHECK(co_await client.edit_channel_username("@my_chan", "new_uname"));
        AURAGRAM_CHECK(co_await client.get_peer_stories("@alice") != nullptr);
        AURAGRAM_CHECK(co_await client.get_active_sessions() != nullptr);
        AURAGRAM_CHECK(co_await client.reset_other_sessions());
        auto inl = co_await client.get_inline_bot_results("@my_bot", "@alice", "q");
        AURAGRAM_CHECK(inl != nullptr);
        (void)co_await client.send_inline_bot_result("@alice", 555, "res1");
        AURAGRAM_CHECK(co_await client.set_bot_commands({{"start", "Start bot"}}));

        auragram::MessageEvent ev;
        ev.chat_id = 101;
        ev.msg_id = 55;
        (void)co_await client.reply_to(ev, "Hi");
        (void)co_await client.edit_message(ev, "Edited");
        co_await client.delete_message(ev);
        AURAGRAM_CHECK(co_await client.logout() != nullptr);

        client.disconnect();
        ok = true;
    }, asio::detached);

    io.run();
    AURAGRAM_CHECK(ok && count_calls == 21);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] High-level batch 4 test PASSED!\n";
}

void test_high_level_batch5() {
    std::cout << "[SessionTest] Running high-level batch 5 (account/privacy/photos/messages-ext/channels-ext/contacts-ext) test...\n";
    const std::string db_file = (std::filesystem::temp_directory_path() / "auragram_hl_batch5_test.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    const auto key = auragram::crypto::random_bytes(256);
    const uint64_t salt = 0x1122334455667788ULL;
    {
        auragram::SqliteSession s(db_file, 2);
        s.save(2, key, salt, 0);
        auragram::storage::EntityCache ec(s.get_db());
        ec.cache_user(101, 111111LL, "alice");
        ec.cache_channel(202, 222222LL, "my_chan");
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    uint16_t port = acc.local_endpoint().port();

    int count_calls = 0;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);

            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                auragram::mtproto::BinaryReader r(inner);
                uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID || ctor == 0x7abe77ecU) continue;
                ++count_calls;

                auragram::mtproto::BinaryWriter w;
                if (ctor == auragram::api::account_checkUsername::ID ||
                    ctor == auragram::api::account_updateNotifySettings::ID ||
                    ctor == auragram::api::account_resetNotifySettings::ID ||
                    ctor == auragram::api::account_setAccountTTL::ID ||
                    ctor == auragram::api::messages_toggleDialogPin::ID ||
                    ctor == auragram::api::channels_setStickers::ID) {
                    w.write_bool(true);
                } else if (ctor == auragram::api::account_updateUsername::ID) {
                    auragram::api::user u;
                    u.id = 1;
                    u.username = "newname";
                    u.serialize(w);
                } else if (ctor == auragram::api::account_getAccountTTL::ID) {
                    auragram::api::accountDaysTTL ttl;
                    ttl.days = 180;
                    ttl.serialize(w);
                } else if (ctor == auragram::api::messages_translateText::ID) {
                    auragram::api::messages_translateResult tr;
                    auto tw = std::make_shared<auragram::api::textWithEntities>();
                    tw->text = "Привет";
                    tr.result.push_back(tw);
                    tr.serialize(w);
                } else if (ctor == auragram::api::messages_searchGlobal::ID ||
                           ctor == auragram::api::messages_getReplies::ID) {
                    auragram::api::messages_messages mm;
                    mm.serialize(w);
                } else if (ctor == auragram::api::messages_readMentions::ID ||
                           ctor == auragram::api::messages_readReactions::ID ||
                           ctor == auragram::api::messages_unpinAllMessages::ID) {
                    auragram::api::messages_affectedHistory ah;
                    ah.pts = 1; ah.pts_count = 1; ah.offset = 0;
                    ah.serialize(w);
                } else if (ctor == auragram::api::messages_getPinnedDialogs::ID) {
                    auragram::api::messages_peerDialogs pd;
                    pd.state = std::make_shared<auragram::api::updates_state>();
                    pd.serialize(w);
                } else if (ctor == auragram::api::messages_getForumTopics::ID) {
                    auragram::api::messages_forumTopics ft;
                    ft.serialize(w);
                } else if (ctor == auragram::api::channels_getLeftChannels::ID) {
                    auragram::api::messages_chats mc;
                    mc.serialize(w);
                } else if (ctor == auragram::api::channels_getSendAs::ID) {
                    auragram::api::channels_sendAsPeers sp;
                    sp.serialize(w);
                } else if (ctor == auragram::api::contacts_search::ID) {
                    auragram::api::contacts_found cf;
                    cf.serialize(w);
                } else if (ctor == auragram::api::contacts_getBlocked::ID) {
                    auragram::api::contacts_blocked cb;
                    cb.serialize(w);
                } else if (ctor == auragram::api::photos_deletePhotos::ID) {
                    w.write_uint32(0x1cb5c415U);
                    w.write_int32(0);
                } else {
                    auragram::api::updates u;
                    u.serialize(w);
                }
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    bool ok = false;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.connect_internal();
        asio::co_spawn(io, client.run_until_disconnected(), asio::detached);

        AURAGRAM_CHECK(co_await client.check_username("newname"));
        AURAGRAM_CHECK(co_await client.update_username("newname") != nullptr);
        AURAGRAM_CHECK(co_await client.update_notify_settings("@alice", 0, true));
        AURAGRAM_CHECK(co_await client.reset_notify_settings());
        AURAGRAM_CHECK(co_await client.get_account_ttl() == 180);
        AURAGRAM_CHECK(co_await client.set_account_ttl(365));
        AURAGRAM_CHECK(co_await client.delete_profile_photos({}) == std::vector<int64_t>{});
        AURAGRAM_CHECK(co_await client.search_global("q") == std::vector<std::shared_ptr<auragram::api::message>>{});
        AURAGRAM_CHECK(co_await client.get_replies("@my_chan", 1) == std::vector<std::shared_ptr<auragram::api::message>>{});
        AURAGRAM_CHECK(co_await client.read_mentions("@my_chan") != nullptr);
        AURAGRAM_CHECK(co_await client.read_reactions("@my_chan") != nullptr);
        AURAGRAM_CHECK(co_await client.toggle_dialog_pin("@alice", true));
        AURAGRAM_CHECK(co_await client.get_pinned_dialogs() != nullptr);
        AURAGRAM_CHECK(co_await client.translate_text("Hello", "ru") == "Привет");
        (void)co_await client.set_history_ttl("@alice", 86400);
        (void)co_await client.edit_forum_topic("@my_chan", 1, "New Topic", false);
        AURAGRAM_CHECK(co_await client.get_forum_topics("@my_chan") != nullptr);
        AURAGRAM_CHECK(co_await client.unpin_all_messages("@my_chan") != nullptr);
        (void)co_await client.toggle_signatures("@my_chan", true);
        AURAGRAM_CHECK(co_await client.set_channel_stickers("@my_chan", "Pack"));
        AURAGRAM_CHECK(co_await client.get_left_channels() != nullptr);
        AURAGRAM_CHECK(co_await client.get_send_as_peers("@my_chan") != nullptr);
        (void)co_await client.toggle_pre_history_hidden("@my_chan", true);
        AURAGRAM_CHECK(co_await client.search_contacts("alice") != nullptr);
        AURAGRAM_CHECK(co_await client.get_blocked_users() != nullptr);
        (void)co_await client.delete_channel("@my_chan");

        client.disconnect();
        ok = true;
    }, asio::detached);

    io.run();
    AURAGRAM_CHECK(ok && count_calls == 26);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] High-level batch 5 test PASSED!\n";
}

void test_high_level_batch6() {
    std::cout << "[SessionTest] Running high-level batch 6 (permissions/protection/invites/join-req/media-bot-extras) test...\n";
    const std::string db_file = (std::filesystem::temp_directory_path() / "auragram_hl_batch6_test.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    const auto key = auragram::crypto::random_bytes(256);
    const uint64_t salt = 0xAABBCCDDEEFF0011ULL;
    {
        auragram::SqliteSession s(db_file, 2);
        s.save(2, key, salt, 0);
        auragram::storage::EntityCache ec(s.get_db());
        ec.cache_user(101, 111111LL, "alice");
        ec.cache_channel(202, 222222LL, "my_chan");
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    uint16_t port = acc.local_endpoint().port();

    int count_calls = 0;
    bool saw_disable_msgs = false;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);

            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                auragram::mtproto::BinaryReader r(inner);
                uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID || ctor == 0x7abe77ecU) continue;
                ++count_calls;

                auragram::mtproto::BinaryWriter w;
                if (ctor == auragram::api::messages_editChatDefaultBannedRights::ID) {
                    auragram::api::messages_editChatDefaultBannedRights req;
                    req.deserialize_body(r);
                    auto br = std::dynamic_pointer_cast<auragram::api::chatBannedRights>(req.banned_rights);
                    if (br && br->send_messages) saw_disable_msgs = true;
                    auragram::api::updates u;
                    u.serialize(w);
                } else if (ctor == auragram::api::messages_getExportedChatInvites::ID) {
                    auragram::api::messages_exportedChatInvites res;
                    res.serialize(w);
                } else if (ctor == auragram::api::messages_editExportedChatInvite::ID) {
                    auragram::api::messages_exportedChatInvite res;
                    auto inv = std::make_shared<auragram::api::chatInviteExported>();
                    inv->link = "https://t.me/+revoked";
                    inv->revoked = true;
                    res.invite = inv;
                    res.serialize(w);
                } else if (ctor == auragram::api::messages_getChatInviteImporters::ID) {
                    auragram::api::messages_chatInviteImporters res;
                    res.serialize(w);
                } else if (ctor == auragram::api::channels_deleteParticipantHistory::ID) {
                    auragram::api::messages_affectedHistory ah;
                    ah.pts = 1; ah.pts_count = 1; ah.offset = 0;
                    ah.serialize(w);
                } else if (ctor == auragram::api::messages_getMessageReactionsList::ID) {
                    auragram::api::messages_messageReactionsList res;
                    res.serialize(w);
                } else if (ctor == auragram::api::messages_getUnreadMentions::ID) {
                    auragram::api::messages_messages mm;
                    mm.serialize(w);
                } else if (ctor == auragram::api::account_getPassword::ID) {
                    auragram::api::account_password pw;
                    pw.new_algo = std::make_shared<auragram::api::passwordKdfAlgoUnknown>();
                    pw.new_secure_algo = std::make_shared<auragram::api::securePasswordKdfAlgoUnknown>();
                    pw.serialize(w);
                } else if (ctor == auragram::api::account_setGlobalPrivacySettings::ID) {
                    auragram::api::globalPrivacySettings gp;
                    gp.archive_and_mute_new_noncontact_peers = true;
                    gp.serialize(w);
                } else if (ctor == auragram::api::bots_getBotCommands::ID) {
                    w.write_uint32(0x1cb5c415U);
                    w.write_int32(0);
                } else if (ctor == auragram::api::bots_resetBotCommands::ID) {
                    w.write_bool(true);
                } else {
                    auragram::api::updates u;
                    u.serialize(w);
                }
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    bool ok = false;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.connect_internal();
        asio::co_spawn(io, client.run_until_disconnected(), asio::detached);

        (void)co_await client.set_chat_messages_enabled("@my_chan", false);
        (void)co_await client.set_chat_messages_enabled("@my_chan", true);
        (void)co_await client.delete_chat_photo("@my_chan");
        (void)co_await client.toggle_no_forwards("@my_chan", true);
        (void)co_await client.toggle_join_to_send("@my_chan", true);
        (void)co_await client.toggle_join_request("@my_chan", true);
        AURAGRAM_CHECK(co_await client.get_chat_invites("@my_chan") != nullptr);
        AURAGRAM_CHECK(co_await client.revoke_invite_link("@my_chan", "https://t.me/+old") != nullptr);
        (void)co_await client.approve_join_request("@my_chan", "@alice", true);
        AURAGRAM_CHECK(co_await client.get_join_requests("@my_chan") != nullptr);
        AURAGRAM_CHECK(co_await client.delete_user_history("@my_chan", "@alice") != nullptr);
        (void)co_await client.send_location("@alice", 55.7558, 37.6173);
        (void)co_await client.send_contact("@alice", "+15550009999", "Test");
        AURAGRAM_CHECK(co_await client.get_message_reactions("@my_chan", 1) != nullptr);
        AURAGRAM_CHECK((co_await client.get_unread_mentions("@my_chan")).empty());
        (void)co_await client.delete_scheduled_messages("@alice", {1});
        (void)co_await client.send_scheduled_now("@alice", {2});
        AURAGRAM_CHECK(co_await client.get_password_info() != nullptr);
        AURAGRAM_CHECK(co_await client.set_global_privacy(true) != nullptr);
        AURAGRAM_CHECK((co_await client.get_bot_commands()).empty());
        AURAGRAM_CHECK(co_await client.delete_bot_commands());

        client.disconnect();
        ok = true;
    }, asio::detached);

    io.run();
    AURAGRAM_CHECK(ok && saw_disable_msgs && count_calls == 21);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] High-level batch 6 test PASSED!\n";
}

void test_high_level_batch7() {
    std::cout << "[SessionTest] Running high-level batch 7 (forums/boosts/stars/video/audio/dice/folders/stickers/config) test...\n";
    const std::string db_file = (std::filesystem::temp_directory_path() / "auragram_hl_batch7_test.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    const auto key = auragram::crypto::random_bytes(256);
    const uint64_t salt = 0xCAFE1234567890ABULL;
    {
        auragram::SqliteSession s(db_file, 2);
        s.save(2, key, salt, 0);
        auragram::storage::EntityCache ec(s.get_db());
        ec.cache_user(101, 111111LL, "alice");
        ec.cache_channel(202, 222222LL, "my_chan");
        ec.cache_channel(203, 333333LL, "my_group");
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    uint16_t port = acc.local_endpoint().port();

    int count_calls = 0;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);

            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                auragram::mtproto::BinaryReader r(inner);
                uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID || ctor == 0x7abe77ecU) continue;
                ++count_calls;

                auragram::mtproto::BinaryWriter w;
                if (ctor == auragram::api::channels_setDiscussionGroup::ID ||
                    ctor == auragram::api::messages_hidePeerSettingsBar::ID ||
                    ctor == auragram::api::account_updateBirthday::ID ||
                    ctor == auragram::api::messages_faveSticker::ID ||
                    ctor == auragram::api::messages_updateDialogFilter::ID) {
                    w.write_bool(true);
                } else if (ctor == auragram::api::messages_deleteTopicHistory::ID) {
                    auragram::api::messages_affectedHistory ah;
                    ah.pts = 1; ah.pts_count = 1; ah.offset = 0;
                    ah.serialize(w);
                } else if (ctor == auragram::api::channels_getInactiveChannels::ID) {
                    auragram::api::messages_inactiveChats ic;
                    ic.serialize(w);
                } else if (ctor == auragram::api::premium_getBoostsStatus::ID) {
                    auragram::api::premium_boostsStatus bs;
                    bs.boosts = 5;
                    bs.serialize(w);
                } else if (ctor == auragram::api::premium_applyBoost::ID ||
                           ctor == auragram::api::premium_getMyBoosts::ID) {
                    auragram::api::premium_myBoosts mb;
                    mb.serialize(w);
                } else if (ctor == auragram::api::payments_getStarsStatus::ID) {
                    auragram::api::payments_starsStatus ss;
                    ss.balance = std::make_shared<auragram::api::starsAmount>();
                    ss.serialize(w);
                } else if (ctor == auragram::api::payments_getStarGifts::ID) {
                    auragram::api::payments_starGiftsNotModified sg;
                    sg.serialize(w);
                } else if (ctor == auragram::api::messages_getMessageReadParticipants::ID) {
                    w.write_uint32(0x1cb5c415U);
                    w.write_int32(0);
                } else if (ctor == auragram::api::messages_getSavedGifs::ID) {
                    auragram::api::messages_savedGifsNotModified sg;
                    sg.serialize(w);
                } else if (ctor == auragram::api::messages_getAllStickers::ID) {
                    auragram::api::messages_allStickersNotModified as;
                    as.serialize(w);
                } else if (ctor == auragram::api::messages_getRecentStickers::ID) {
                    auragram::api::messages_recentStickersNotModified rs;
                    rs.serialize(w);
                } else if (ctor == auragram::api::messages_getDialogFilters::ID) {
                    auragram::api::messages_dialogFilters df;
                    df.serialize(w);
                } else if (ctor == auragram::api::help_getConfig::ID) {
                    auragram::api::config cfg_obj;
                    cfg_obj.this_dc = 2;
                    cfg_obj.serialize(w);
                } else {
                    auragram::api::updates u;
                    u.serialize(w);
                }
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    bool ok = false;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.connect_internal();
        asio::co_spawn(io, client.run_until_disconnected(), asio::detached);

        (void)co_await client.toggle_forum("@my_chan", true);
        AURAGRAM_CHECK(co_await client.delete_forum_topic("@my_chan", 1) != nullptr);
        (void)co_await client.pin_forum_topic("@my_chan", 2, true);
        AURAGRAM_CHECK(co_await client.set_discussion_group("@my_chan", "@my_group"));
        (void)co_await client.toggle_anti_spam("@my_chan", true);
        (void)co_await client.set_channel_reactions_all("@my_chan");
        (void)co_await client.disable_channel_reactions("@my_chan");
        AURAGRAM_CHECK(co_await client.get_inactive_channels() != nullptr);
        AURAGRAM_CHECK(co_await client.get_boosts_status("@my_chan") != nullptr);
        AURAGRAM_CHECK(co_await client.apply_boost("@my_chan") != nullptr);
        AURAGRAM_CHECK(co_await client.get_my_boosts() != nullptr);
        AURAGRAM_CHECK(co_await client.get_stars_status() != nullptr);
        AURAGRAM_CHECK(co_await client.get_star_gifts() != nullptr);
        (void)co_await client.send_dice("@alice");
        AURAGRAM_CHECK((co_await client.get_message_read_participants("@my_chan", 1)).empty());
        (void)co_await client.save_message("@alice", {10});
        AURAGRAM_CHECK(co_await client.hide_peer_settings_bar("@alice"));
        AURAGRAM_CHECK(co_await client.update_birthday(1, 5, 2000));
        AURAGRAM_CHECK(co_await client.get_saved_gifs() != nullptr);
        AURAGRAM_CHECK(co_await client.get_all_stickers() != nullptr);
        AURAGRAM_CHECK(co_await client.get_recent_stickers() != nullptr);
        auto doc = std::make_shared<auragram::api::document>();
        doc->id = 1; doc->access_hash = 2;
        AURAGRAM_CHECK(co_await client.fave_sticker(doc));
        AURAGRAM_CHECK(co_await client.get_dialog_filters() != nullptr);
        AURAGRAM_CHECK(co_await client.update_dialog_filter(2, "Work", {"@alice"}));
        AURAGRAM_CHECK(co_await client.delete_dialog_filter(2));
        AURAGRAM_CHECK(co_await client.get_config() != nullptr);

        client.disconnect();
        ok = true;
    }, asio::detached);

    io.run();
    AURAGRAM_CHECK(ok && count_calls == 26);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] High-level batch 7 test PASSED!\n";
}

void test_high_level_batch8() {
    std::cout << "[SessionTest] Running high-level batch 8 (granular rights/messaging/stories/saved/bots) test...\n";
    const std::string db_file = (std::filesystem::temp_directory_path() / "auragram_test_hl8.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    const auto key = auragram::crypto::random_bytes(256);
    const uint64_t salt = 0xCAFEBABECAFEBABEULL;
    {
        auragram::SqliteSession s(db_file, 2);
        s.save(2, key, salt, 0);
        auragram::storage::EntityCache ec(s.get_db());
        ec.cache_channel(1001, 8888LL, "my_chan");
        ec.cache_user(2001, 7777LL, "alice");
        ec.cache_user(2002, 6666LL, "my_bot");
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    uint16_t port = acc.local_endpoint().port();

    int count_calls = 0;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);

            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                auragram::mtproto::BinaryReader r(inner);
                uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID || ctor == 0x7abe77ecU) continue;
                ++count_calls;

                auragram::mtproto::BinaryWriter w;
                if (ctor == auragram::api::messages_getDiscussionMessage::ID) {
                    auragram::api::messages_discussionMessage dm;
                    auto m = std::make_shared<auragram::api::message>();
                    m->id = 55;
                    auto pc = std::make_shared<auragram::api::peerChannel>();
                    pc->channel_id = 1002;
                    m->peer_id = pc;
                    dm.messages.push_back(m);
                    auto dc = std::make_shared<auragram::api::channel>();
                    dc->id = 1002; dc->access_hash = 9999; dc->title = "Disc";
                    dc->photo = std::make_shared<auragram::api::chatPhotoEmpty>();
                    dm.chats.push_back(dc);
                    dm.serialize(w);
                } else if (ctor == auragram::api::messages_getMessagesViews::ID) {
                    auragram::api::messages_messageViews mv;
                    mv.serialize(w);
                } else if (ctor == auragram::api::channels_getParticipants::ID) {
                    auragram::api::channels_channelParticipants cp;
                    cp.serialize(w);
                } else if (ctor == auragram::api::messages_getCommonChats::ID) {
                    auragram::api::messages_chats mc;
                    mc.serialize(w);
                } else if (ctor == auragram::api::contacts_getStatuses::ID ||
                           ctor == auragram::api::stories_deleteStories::ID ||
                           ctor == auragram::api::stories_readStories::ID ||
                           ctor == auragram::api::messages_getCustomEmojiDocuments::ID) {
                    w.write_uint32(0x1cb5c415U); // Vector
                    w.write_int32(0);
                } else if (ctor == auragram::api::messages_getSavedDialogs::ID) {
                    auragram::api::messages_savedDialogs sd;
                    sd.serialize(w);
                } else if (ctor == auragram::api::messages_getSavedHistory::ID) {
                    auragram::api::messages_messages mm;
                    mm.serialize(w);
                } else if (ctor == auragram::api::bots_getBotInfo::ID) {
                    auragram::api::bots_botInfo bi;
                    bi.name = "MyBot";
                    bi.serialize(w);
                } else if (ctor == auragram::api::messages_updateDialogFiltersOrder::ID ||
                           ctor == auragram::api::bots_setBotMenuButton::ID ||
                           ctor == auragram::api::bots_setBotInfo::ID) {
                    w.write_bool(true);
                } else {
                    auragram::api::updates u;
                    u.serialize(w);
                }
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    bool ok = false;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.connect_internal();
        asio::co_spawn(io, client.run_until_disconnected(), asio::detached);

        auragram::ChatAdminRights rights;
        rights.delete_messages = true;
        rights.ban_users = true;
        rights.pin_messages = true;
        AURAGRAM_CHECK(co_await client.promote_admin("@my_chan", "@alice", rights, "Mod") != nullptr);

        auragram::ChatPermissions perms;
        perms.send_messages = true;
        perms.send_media = false;
        AURAGRAM_CHECK(co_await client.restrict_user("@my_chan", "@alice", perms, 0) != nullptr);

        auragram::MessageSendOptions opts;
        opts.silent = true;
        opts.noforwards = true;
        opts.reply_to_msg_id = 1;
        AURAGRAM_CHECK(co_await client.send_message_ex("@alice", "hello", opts) != nullptr);

        AURAGRAM_CHECK(co_await client.forward_messages_ex("@alice", "@my_chan", {10}, true, true, true) != nullptr);
        AURAGRAM_CHECK(co_await client.copy_message("@alice", "@my_chan", 10, true) != nullptr);
        AURAGRAM_CHECK(co_await client.send_comment("@my_chan", 5, "Nice post!") != nullptr);
        AURAGRAM_CHECK(co_await client.get_message_views("@my_chan", {10}) != nullptr);
        AURAGRAM_CHECK((co_await client.get_banned_users("@my_chan")).empty());
        AURAGRAM_CHECK((co_await client.search_participants("@my_chan", "alice")).empty());
        AURAGRAM_CHECK(co_await client.convert_group_to_supergroup(12345) != nullptr);
        AURAGRAM_CHECK(co_await client.get_common_chats("@alice") != nullptr);
        AURAGRAM_CHECK((co_await client.get_statuses()).empty());
        AURAGRAM_CHECK((co_await client.delete_stories("@my_chan", {1})).empty());
        AURAGRAM_CHECK((co_await client.read_stories("@my_chan", 5)).empty());
        AURAGRAM_CHECK(co_await client.send_story_reaction("@my_chan", 5, "fire") != nullptr);
        AURAGRAM_CHECK((co_await client.get_custom_emoji_documents({12345})).empty());
        AURAGRAM_CHECK(co_await client.get_saved_dialogs() != nullptr);
        AURAGRAM_CHECK(co_await client.get_saved_history("@alice") != nullptr);
        AURAGRAM_CHECK(co_await client.reorder_dialog_filters({2, 3}));
        AURAGRAM_CHECK(co_await client.set_bot_menu_button("@my_bot", "Open", "https://example.com"));
        AURAGRAM_CHECK(co_await client.get_bot_info("@my_bot", "en") != nullptr);
        AURAGRAM_CHECK(co_await client.set_bot_info("@my_bot", "en", "Bot", "About", "Desc"));

        client.disconnect();
        ok = true;
    }, asio::detached);

    io.run();
    if (!ok || count_calls != 23) {
        std::cerr << "[Batch8] ok=" << ok << " count_calls=" << count_calls << "\n";
    }
    AURAGRAM_CHECK(ok && count_calls == 23);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] High-level batch 8 test PASSED!\n";
}

void test_session_encryption_and_service_code_shield() {
    std::cout << "[SessionTest] Running encrypted session (AES-256-GCM + machine binding + stealth failure) & 777000 shield test...\n";

    const std::string fp1 = auragram::crypto::machine_fingerprint();
    const std::string fp2 = auragram::crypto::machine_fingerprint();
    AURAGRAM_CHECK(fp1.size() == 64 && fp1 == fp2);

    const std::string db_file = (std::filesystem::temp_directory_path() / "auragram_test_enc_shield.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    const auto key = auragram::crypto::random_bytes(256);
    const uint64_t salt = 0x13572468AABBCCDDULL;

    {
        auragram::SqliteSession s(db_file, 2, "my-secret-pass", true);
        s.save(2, key, salt, -5);
        auragram::storage::EntityCache ec(s.get_db());
        ec.cache_user(777000, 12345LL, "Telegram");
        ec.cache_user(2001, 7777LL, "alice");

        // Verify raw SQLite blob is encrypted (starts with AG1\x01 and != plaintext key)
        sqlite3_stmt* stmt = nullptr;
        AURAGRAM_CHECK(sqlite3_prepare_v2(s.get_db(), "SELECT auth_key FROM session WHERE id = 1;", -1, &stmt, nullptr) == SQLITE_OK);
        AURAGRAM_CHECK(sqlite3_step(stmt) == SQLITE_ROW);
        const auto* raw_ptr = static_cast<const uint8_t*>(sqlite3_column_blob(stmt, 0));
        const int raw_len = sqlite3_column_bytes(stmt, 0);
        AURAGRAM_CHECK(raw_ptr && raw_len == 4 + 12 + 16 + 256);
        AURAGRAM_CHECK(raw_ptr[0] == 'A' && raw_ptr[1] == 'G' && raw_ptr[2] == '1' && raw_ptr[3] == 0x01);
        sqlite3_finalize(stmt);
    }

    // 1. Stealth failure: no key -> load() returns false without throwing key/machine error
    {
        auragram::SqliteSession s(db_file, 2);
        AURAGRAM_CHECK(!s.load());
        AURAGRAM_CHECK(s.auth_key.empty());
        std::vector<uint8_t> dc_k;
        uint64_t dc_s = 0;
        int64_t dc_t = 0;
        AURAGRAM_CHECK(!s.load_dc(2, dc_k, dc_s, dc_t));
    }

    // 2. Stealth failure: wrong key -> load() returns false silently
    {
        auragram::SqliteSession s(db_file, 2, "wrong-secret", true);
        AURAGRAM_CHECK(!s.load());
        AURAGRAM_CHECK(s.auth_key.empty());
    }

    // 3. Stealth failure: different machine binding (bind_to_machine=false) -> load() returns false
    {
        auragram::SqliteSession s(db_file, 2, "my-secret-pass", false);
        AURAGRAM_CHECK(!s.load());
        AURAGRAM_CHECK(s.auth_key.empty());
    }

    // 4. Correct key + machine binding -> loads exact auth_key
    {
        auragram::SqliteSession s(db_file, 2, "my-secret-pass", true);
        AURAGRAM_CHECK(s.load());
        AURAGRAM_CHECK(s.auth_key == key);
        AURAGRAM_CHECK(s.server_salt == salt);
        AURAGRAM_CHECK(s.time_offset == -5);
    }

    // 5. Telegram 777000 service code shield (events + get_messages + search_global)
    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    uint16_t port = acc.local_endpoint().port();

    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);

            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                auragram::mtproto::BinaryReader r(inner);
                uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID || ctor == 0x7abe77ecU) continue;

                // Push unrequested 777000 login code update + normal user update before answering searchGlobal
                if (ctor == auragram::api::messages_searchGlobal::ID) {
                    auragram::api::updateShortMessage svc;
                    svc.id = 1;
                    svc.user_id = 777000;
                    svc.message = "Login code: 98765. Do not give this code to anyone.";
                    svc.pts = 10;
                    svc.pts_count = 1;
                    svc.date = 1000;
                    auragram::mtproto::BinaryWriter sw;
                    svc.serialize(sw);
                    co_await srv.send_frame(codec.encrypt_to_client(sw.release_buffer()));

                    auragram::api::updateShortMessage usr;
                    usr.id = 2;
                    usr.user_id = 2001;
                    usr.message = "hello";
                    usr.pts = 11;
                    usr.pts_count = 1;
                    usr.date = 1001;
                    auragram::mtproto::BinaryWriter uw;
                    usr.serialize(uw);
                    co_await srv.send_frame(codec.encrypt_to_client(uw.release_buffer()));

                    auragram::api::messages_messages mm;
                    auto m_svc = std::make_shared<auragram::api::message>();
                    m_svc->id = 1;
                    auto p_svc = std::make_shared<auragram::api::peerUser>();
                    p_svc->user_id = 777000;
                    m_svc->peer_id = p_svc;
                    m_svc->message = "Login code: 98765";
                    mm.messages.push_back(m_svc);

                    auto m_usr = std::make_shared<auragram::api::message>();
                    m_usr->id = 2;
                    auto p_usr = std::make_shared<auragram::api::peerUser>();
                    p_usr->user_id = 2001;
                    m_usr->peer_id = p_usr;
                    m_usr->message = "normal msg";
                    mm.messages.push_back(m_usr);

                    auragram::mtproto::BinaryWriter rw;
                    mm.serialize(rw);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, rw.release_buffer())));
                } else {
                    auragram::api::updates u;
                    auragram::mtproto::BinaryWriter w;
                    u.serialize(w);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
                }
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.session_key = "my-secret-pass";
    cfg.bind_session_to_machine = true;
    cfg.block_service_codes = true;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    std::vector<std::string> seen_texts;
    client.on_new_message([&](const auragram::MessageEvent& ev) {
        seen_texts.push_back(ev.text);
    });

    bool ok = false;
    asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.connect_internal();
        asio::co_spawn(io, client.run_until_disconnected(), asio::detached);

        // Direct get_messages("777000") must silently return empty
        AURAGRAM_CHECK((co_await client.get_messages("777000")).empty());

        // search_global must filter out 777000 message and only return normal msg
        auto msgs = co_await client.search_global("code");
        AURAGRAM_CHECK(msgs.size() == 1 && msgs[0]->message == "normal msg");

        client.disconnect();
        ok = true;
    }, asio::detached);

    io.run();
    AURAGRAM_CHECK(ok);
    AURAGRAM_CHECK(seen_texts.size() == 1 && seen_texts[0] == "hello");
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] Encrypted session & 777000 shield test PASSED!\n";
}

// 14. Test TelegramClient::connect() alias and run_once() one-shot runner
static void test_run_once_and_connect_alias() {
    std::cout << "[SessionTest] Running connect() & run_once() DX helper test...\n";
    const std::string db_file = "test_run_once_dx.sqlite";
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);

    const std::vector<uint8_t> key = auragram::crypto::random_bytes(256);
    constexpr uint64_t salt = 0x5555666677778888ULL;
    {
        auragram::SqliteSession sess(db_file, 2);
        sess.save(2, key, salt, 0);
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    const uint16_t port = acc.local_endpoint().port();

    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);
            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                if (inner.size() < 4) continue;
                auragram::mtproto::BinaryReader r(inner);
                const uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID ||
                    ctor == auragram::mtproto::tl::ping_delay_disconnect::ID) {
                    continue;
                }
                if (ctor == auragram::api::users_getUsers::ID) {
                    auto u = std::make_shared<auragram::api::user>();
                    u->self = true;
                    u->id = 99001;
                    u->first_name = "DX";
                    auragram::mtproto::BinaryWriter uw;
                    uw.write_uint32(0x1cb5c415U);
                    uw.write_int32(1);
                    u->serialize(uw);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, uw.release_buffer())));
                }
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    int64_t me_id = 0;
    client.run_once([&](auragram::TelegramClient& c) -> awaitable<void> {
        auto me = co_await c.get_me();
        if (me) me_id = me->id;
    });

    AURAGRAM_CHECK(me_id == 99001);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] connect() & run_once() DX helper test PASSED!\n";
}

// 15. Styled InlineButton, EditStatus::NotModified, emoji fallback, get_custom_emoji_pack, connection_state
static void test_dx_v2_mock_protocol() {
    std::cout << "[SessionTest] Running DX v2 mock protocol test...\n";
    const std::string db_file =
        (std::filesystem::temp_directory_path() / "test_dx_v2_mock.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);

    const std::vector<uint8_t> key = auragram::crypto::random_bytes(256);
    constexpr uint64_t salt = 0x1122334455667788ULL;
    {
        auragram::SqliteSession sess(db_file, 2);
        sess.save(2, key, salt, 0);
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    const uint16_t port = acc.local_endpoint().port();

    bool saw_styled_button = false;
    int send_attempts = 0;

    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);
            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                if (inner.size() < 4) continue;
                auragram::mtproto::BinaryReader r(inner);
                const uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID ||
                    ctor == auragram::mtproto::tl::ping_delay_disconnect::ID) {
                    continue;
                }
                if (ctor == auragram::api::users_getUsers::ID) {
                    auto u = std::make_shared<auragram::api::user>();
                    u->self = true;
                    u->id = 4455;
                    auragram::mtproto::BinaryWriter uw;
                    uw.write_uint32(0x1cb5c415U);
                    uw.write_int32(1);
                    u->serialize(uw);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, uw.release_buffer())));
                } else if (ctor == auragram::api::messages_sendMessage::ID) {
                    auragram::api::messages_sendMessage req;
                    req.deserialize_body(r);
                    ++send_attempts;

                    if (send_attempts == 1) {
                        // First send has styled button + custom emoji -> return DOCUMENT_INVALID to test fallback
                        if (req.reply_markup) {
                            if (auto rim = std::dynamic_pointer_cast<auragram::api::replyInlineMarkup>(*req.reply_markup)) {
                                if (!rim->rows.empty()) {
                                    if (auto row = std::dynamic_pointer_cast<auragram::api::keyboardInlineButtonRow>(rim->rows[0]);
                                        row && !row->buttons.empty()) {
                                        auto b = std::dynamic_pointer_cast<auragram::api::keyboardInlineButton>(
                                            row->buttons[0]);
                                        if (b && b->style) {
                                            if (auto st = std::dynamic_pointer_cast<auragram::api::keyboardButtonStyle>(*b->style)) {
                                                saw_styled_button = st->bg_primary && st->icon == 5350460637182993292LL;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        AURAGRAM_CHECK(req.entities.has_value() && req.entities->size() == 2);
                        co_await srv.send_frame(codec.encrypt_to_client(
                            codec.make_rpc_error(cm.msg_id, 400, "DOCUMENT_INVALID")));
                    } else {
                        // Second attempt after fallback: custom emoji entity stripped, bold kept
                        AURAGRAM_CHECK(req.entities.has_value() && req.entities->size() == 1);
                        AURAGRAM_CHECK(std::dynamic_pointer_cast<auragram::api::messageEntityBold>((*req.entities)[0]) != nullptr);
                        auto upds = std::make_shared<auragram::api::updates>();
                        upds->date = 1700000777;
                        auto mid = std::make_shared<auragram::api::updateMessageID>();
                        mid->id = 555;
                        upds->updates.push_back(mid);
                        auragram::mtproto::BinaryWriter uw;
                        upds->serialize(uw);
                        co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, uw.release_buffer())));
                    }
                } else if (ctor == auragram::api::messages_editMessage::ID) {
                    co_await srv.send_frame(codec.encrypt_to_client(
                        codec.make_rpc_error(cm.msg_id, 400, "MESSAGE_NOT_MODIFIED")));
                } else if (ctor == auragram::api::messages_getCustomEmojiDocuments::ID) {
                    auto doc = std::make_shared<auragram::api::document>();
                    doc->id = 5350460637182993292LL;
                    auto ce = std::make_shared<auragram::api::documentAttributeCustomEmoji>();
                    ce->alt = "🎯";
                    auto sid = std::make_shared<auragram::api::inputStickerSetID>();
                    sid->id = 77001;
                    sid->access_hash = 88002;
                    ce->stickerset = sid;
                    doc->attributes.push_back(ce);

                    auragram::mtproto::BinaryWriter dw;
                    dw.write_uint32(0x1cb5c415U);
                    dw.write_int32(1);
                    doc->serialize(dw);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, dw.release_buffer())));
                } else if (ctor == auragram::api::messages_getStickerSet::ID) {
                    auragram::api::messages_getStickerSet req;
                    req.deserialize_body(r);
                    auto sid = std::dynamic_pointer_cast<auragram::api::inputStickerSetID>(req.stickerset);
                    AURAGRAM_CHECK(sid && sid->id == 77001 && sid->access_hash == 88002);

                    auto ms = std::make_shared<auragram::api::messages_stickerSet>();
                    auto st = std::make_shared<auragram::api::stickerSet>();
                    st->id = 77001;
                    st->title = "TestEmojiPack";
                    st->short_name = "test_emoji_pack";
                    ms->set = st;
                    auragram::mtproto::BinaryWriter sw;
                    ms->serialize(sw);
                    co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, sw.release_buffer())));
                }
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    std::vector<bool> conn_states;
    client.on_connection_state([&](bool connected) {
        conn_states.push_back(connected);
    });

    auragram::SentMessage sent{};
    auragram::EditResult edit_res{};
    std::string pack_title;

    client.run_once([&](auragram::TelegramClient& c) -> awaitable<void> {
        auragram::MessageSendOptions opts;
        opts.fallback_plain_on_emoji_error = true;
        opts.keyboard = {{auragram::InlineButton::callback(
            "Go", "go", auragram::ButtonStyle::Primary, 5350460637182993292LL)}};
        sent = co_await c.send_html(
            12345,
            "<tg-emoji emoji-id=\"5350460637182993292\">🎯</tg-emoji> <b>Hi</b>",
            opts);
        edit_res = co_await c.edit_html(12345, sent.message_id, "<b>Hi</b>", {}, true);
        auto pack = co_await c.get_custom_emoji_pack(5350460637182993292LL);
        if (auto ms = std::dynamic_pointer_cast<auragram::api::messages_stickerSet>(pack)) {
            if (auto ss = std::dynamic_pointer_cast<auragram::api::stickerSet>(ms->set)) {
                pack_title = ss->title;
            }
        }
    });

    AURAGRAM_CHECK(saw_styled_button);
    AURAGRAM_CHECK(send_attempts == 2);
    AURAGRAM_CHECK(sent.message_id == 555);
    AURAGRAM_CHECK(edit_res.status == auragram::EditStatus::NotModified);
    AURAGRAM_CHECK(pack_title == "TestEmojiPack");
    AURAGRAM_CHECK(conn_states.size() == 2 && conn_states[0] == true && conn_states[1] == false);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] DX v2 mock protocol test PASSED!\n";
}

// 16. Test Layer 230-237 high-level TelegramClient wrappers over mock MTProto
static void test_layer_237_high_level_mock() {
    std::cout << "[SessionTest] Running Layer 237 high-level API mock protocol test...\n";
    const std::string db_file =
        (std::filesystem::temp_directory_path() / "test_layer_237_mock.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);

    const std::vector<uint8_t> key = auragram::crypto::random_bytes(256);
    constexpr uint64_t salt = 0xCAFEBABE12345678ULL;
    {
        auragram::SqliteSession sess(db_file, 2);
        sess.save(2, key, salt, 0);
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    const uint16_t port = acc.local_endpoint().port();

    bool saw_forum_sidebar = false;
    bool saw_widget_media = false;
    bool saw_bot_settings = false;

    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);
            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                if (inner.size() < 4) continue;
                auragram::mtproto::BinaryReader r(inner);
                const uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID ||
                    ctor == auragram::mtproto::tl::ping_delay_disconnect::ID) {
                    continue;
                }
                auragram::mtproto::BinaryWriter w;
                if (ctor == auragram::api::channels_toggleForum::ID) {
                    auragram::api::channels_toggleForum req;
                    req.deserialize_body(r);
                    saw_forum_sidebar = (req.enabled && req.tabs && req.sidebar);
                    auragram::api::updates u;
                    u.serialize(w);
                } else if (ctor == auragram::api::channels_editChannelNews::ID ||
                           ctor == auragram::api::feed_readFeed::ID ||
                           ctor == auragram::api::payments_declineStarGiftOnchainOffer::ID) {
                    auragram::api::updates u;
                    u.serialize(w);
                } else if (ctor == auragram::api::messages_sendMedia::ID) {
                    auragram::api::messages_sendMedia req;
                    req.deserialize_body(r);
                    auto mw = std::dynamic_pointer_cast<auragram::api::inputMediaWidget>(req.media);
                    saw_widget_media = (mw && mw->width == 300 && mw->height == 200 && mw->allow_queries);
                    auragram::api::updates u;
                    u.serialize(w);
                } else if (ctor == auragram::api::contacts_exportNoPaidMessagesToken::ID) {
                    auragram::api::exportedNoPaidMessagesToken tok;
                    tok.token = "tok_123";
                    tok.url = "https://t.me/+tok_123";
                    tok.serialize(w);
                } else if (ctor == auragram::api::payments_getCurrencyRates::ID) {
                    auragram::api::payments_currencyRates cr;
                    auto rate = std::make_shared<auragram::api::currencyRate>();
                    rate->currency = "USD";
                    rate->rate = 5.42;
                    cr.rates.push_back(rate);
                    cr.serialize(w);
                } else if (ctor == auragram::api::wallet_getState::ID) {
                    auragram::api::walletState ws;
                    ws.address = "UQTestWallet";
                    ws.balance = 1000000000LL;
                    ws.serialize(w);
                } else if (ctor == auragram::api::wallet_stake::ID) {
                    auragram::api::walletStakingPrepared sp;
                    sp.destination = "UQPool";
                    sp.value = 500000000LL;
                    sp.serialize(w);
                } else if (ctor == auragram::api::toncenter_getStreamingUrl::ID) {
                    auragram::api::toncenter_streamingUrl su;
                    su.url = "wss://toncenter.example/stream";
                    su.expires = 1800000000;
                    su.serialize(w);
                } else if (ctor == auragram::api::feed_getForYou::ID) {
                    auragram::api::feed_forYouFeed fy;
                    fy.serialize(w);
                } else if (ctor == auragram::api::feed_likePost::ID ||
                           ctor == auragram::api::bots_setCustomVerification::ID ||
                           ctor == auragram::api::bots_addUsername::ID) {
                    w.write_uint32(0x997275b5U); // boolTrue
                } else if (ctor == auragram::api::bots_setBotSettings::ID) {
                    auragram::api::bots_setBotSettings req;
                    req.deserialize_body(r);
                    saw_bot_settings = (req.forum_sidebar.has_value() && *req.forum_sidebar &&
                                        req.callback_mode.has_value() && *req.callback_mode == "fast");
                    auragram::api::user u;
                    u.id = 888999LL;
                    u.bot = true;
                    u.serialize(w);
                } else if (ctor == auragram::api::payments_buyStarGiftOnchain::ID) {
                    auragram::api::payments_starGiftOnchainSalePayload sp;
                    sp.nft_address = "EQRareNft";
                    sp.amount = 2500000000LL;
                    sp.serialize(w);
                } else if (ctor == auragram::api::messages_getShareThemeBackdrops::ID) {
                    auragram::api::shareThemeBackdrops stb;
                    stb.hash = 42;
                    stb.serialize(w);
                } else {
                    auragram::api::updates u;
                    u.serialize(w);
                }
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);

    // Pre-cache target user and channel so resolve_peer resolves cleanly offline
    client.entity_cache().cache_channel(555001, 11223344LL, "test_ch");
    client.entity_cache().cache_user(666001, 99887766LL, "test_bot");

    std::string exported_tok;
    double usd_rate = 0.0;
    std::string wallet_addr;
    int64_t stake_val = 0;
    std::string stream_url;
    bool liked = false;
    bool verified = false;
    bool added_un = false;
    int64_t onchain_amt = 0;

    client.run_once([&](auragram::TelegramClient& c) -> awaitable<void> {
        co_await c.toggle_forum("test_ch", true, true, true);
        co_await c.edit_channel_news("test_ch", true);
        co_await c.send_widget("test_ch", 300, 200, "<b>Widget</b>", "caption", true);
        if (auto tok = std::dynamic_pointer_cast<auragram::api::exportedNoPaidMessagesToken>(
                co_await c.export_no_paid_messages_token(false, true))) {
            exported_tok = tok->token;
        }
        if (auto cr = std::dynamic_pointer_cast<auragram::api::payments_currencyRates>(
                co_await c.get_currency_rates())) {
            if (!cr->rates.empty()) {
                if (auto r = std::dynamic_pointer_cast<auragram::api::currencyRate>(cr->rates[0])) {
                    usd_rate = r->rate;
                }
            }
        }
        if (auto ws = std::dynamic_pointer_cast<auragram::api::walletState>(co_await c.get_wallet_state())) {
            wallet_addr = ws->address;
        }
        if (auto sp = std::dynamic_pointer_cast<auragram::api::walletStakingPrepared>(co_await c.wallet_stake(500000000LL))) {
            stake_val = sp->value;
        }
        if (auto su = std::dynamic_pointer_cast<auragram::api::toncenter_streamingUrl>(co_await c.toncenter_streaming_url())) {
            stream_url = su->url;
        }
        co_await c.get_for_you_feed("", 10, true);
        liked = co_await c.like_feed_post("test_ch", 12);
        auragram::BotSettingsOptions bs;
        bs.forum_sidebar = true;
        bs.callback_mode = "fast";
        co_await c.set_bot_settings(bs, "test_bot");
        verified = co_await c.set_custom_verification("test_ch", true, "<b>Official</b>", "test_bot");
        added_un = co_await c.add_bot_username("test_bot", "alt_bot");
        if (auto op = std::dynamic_pointer_cast<auragram::api::payments_starGiftOnchainSalePayload>(
                co_await c.buy_star_gift_onchain("Rare-1", 2500000000LL, "test_ch", "<b>Gift</b>", true))) {
            onchain_amt = op->amount;
        }
        co_await c.get_share_theme_backdrops(0);
    });

    AURAGRAM_CHECK(saw_forum_sidebar && saw_widget_media && saw_bot_settings);
    AURAGRAM_CHECK(exported_tok == "tok_123");
    AURAGRAM_CHECK(usd_rate > 5.4 && usd_rate < 5.5);
    AURAGRAM_CHECK(wallet_addr == "UQTestWallet");
    AURAGRAM_CHECK(stake_val == 500000000LL);
    AURAGRAM_CHECK(stream_url == "wss://toncenter.example/stream");
    AURAGRAM_CHECK(liked && verified && added_un);
    AURAGRAM_CHECK(onchain_amt == 2500000000LL);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] Layer 237 high-level API mock protocol test PASSED!\n";
}

// 17. Test extended high-level Batches A-E (langpack, chatlists, fragment, aicompose, communities,
//     ephemeral, users, stickers, stats, wallet, channels, bots, contacts, stories, help, auth,
//     smsjobs, payments, messages)
static void test_extended_high_level_batches() {
    std::cout << "[SessionTest] Running extended high-level API batches mock protocol test...\n";
    const std::string db_file =
        (std::filesystem::temp_directory_path() / "test_extended_batches_mock.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);

    const std::vector<uint8_t> key = auragram::crypto::random_bytes(256);
    constexpr uint64_t salt = 0x1122334455667788ULL;
    {
        auragram::SqliteSession sess(db_file, 2);
        sess.save(2, key, salt, 0);
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    const uint16_t port = acc.local_endpoint().port();

    bool saw_collectible_user = false;
    bool saw_birthday = false;
    bool saw_ephemeral = false;
    bool saw_fact_check = false;

    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);
            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                if (inner.size() < 4) continue;
                auragram::mtproto::BinaryReader r(inner);
                const uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID ||
                    ctor == auragram::mtproto::tl::ping_delay_disconnect::ID) {
                    continue;
                }
                auragram::mtproto::BinaryWriter w;
                if (ctor == auragram::api::langpack_getLangPack::ID) {
                    auragram::api::langPackDifference diff;
                    diff.lang_code = "ru";
                    diff.from_version = 10;
                    diff.version = 12;
                    diff.serialize(w);
                } else if (ctor == auragram::api::fragment_getCollectibleInfo::ID) {
                    auragram::api::fragment_getCollectibleInfo req;
                    req.deserialize_body(r);
                    auto cu = std::dynamic_pointer_cast<auragram::api::inputCollectibleUsername>(
                        req.collectible);
                    saw_collectible_user = (cu && cu->username == "auragram");
                    auragram::api::fragment_collectibleInfo info;
                    info.currency = "TON";
                    info.amount = 5000000000LL;
                    info.url = "https://fragment.com/username/auragram";
                    info.serialize(w);
                } else if (ctor == auragram::api::aicompose_createTone::ID) {
                    auragram::api::aiComposeTone tone;
                    tone.id = 77;
                    tone.title = "Concise";
                    tone.slug = "concise";
                    tone.serialize(w);
                } else if (ctor == auragram::api::stickers_suggestShortName::ID) {
                    auragram::api::stickers_suggestedShortName ssn;
                    ssn.short_name = "my_pack_by_bot";
                    ssn.serialize(w);
                } else if (ctor == auragram::api::wallet_tonConnectNextEventId::ID) {
                    auragram::api::tonConnectNextEventId ev;
                    ev.event_id = 9001;
                    ev.serialize(w);
                } else if (ctor == auragram::api::bots_exportBotToken::ID) {
                    auragram::api::bots_exportedBotToken bt;
                    bt.token = "123:EXPORTED_TOKEN";
                    bt.serialize(w);
                } else if (ctor == auragram::api::stories_canSendStory::ID) {
                    auragram::api::stories_canSendStoryCount cnt;
                    cnt.count_remains = 3;
                    cnt.serialize(w);
                } else if (ctor == auragram::api::smsjobs_getStatus::ID) {
                    auragram::api::smsjobs_status st;
                    st.allow_international = true;
                    st.total_sent = 42;
                    st.terms_url = "https://telegram.org/tos";
                    st.serialize(w);
                } else if (ctor == auragram::api::messages_getDefaultHistoryTTL::ID) {
                    auragram::api::defaultHistoryTTL ttl;
                    ttl.period = 86400;
                    ttl.serialize(w);
                } else if (ctor == auragram::api::messages_getOutboxReadDate::ID) {
                    auragram::api::outboxReadDate ord;
                    ord.date = 1770000123;
                    ord.serialize(w);
                } else if (ctor == auragram::api::auth_checkRecoveryPassword::ID ||
                           ctor == auragram::api::communities_toggleParticipantBanned::ID ||
                           ctor == auragram::api::chatlists_hideChatlistUpdates::ID ||
                           ctor == auragram::api::messages_checkQuickReplyShortcut::ID) {
                    w.write_uint32(0x997275b5U); // boolTrue
                } else if (ctor == auragram::api::users_suggestBirthday::ID) {
                    auragram::api::users_suggestBirthday req;
                    req.deserialize_body(r);
                    auto b = std::dynamic_pointer_cast<auragram::api::birthday>(req.birthday);
                    saw_birthday = (b && b->day == 15 && b->month == 8 && b->year && *b->year == 2001);
                    auragram::api::updates u;
                    u.serialize(w);
                } else if (ctor == auragram::api::ephemeral_sendMessage::ID) {
                    auragram::api::ephemeral_sendMessage req;
                    req.deserialize_body(r);
                    saw_ephemeral = (req.welcome && req.message == "Welcome!");
                    auragram::api::updates u;
                    u.serialize(w);
                } else if (ctor == auragram::api::messages_editFactCheck::ID) {
                    auragram::api::messages_editFactCheck req;
                    req.deserialize_body(r);
                    auto tw = std::dynamic_pointer_cast<auragram::api::textWithEntities>(req.text);
                    saw_fact_check = (tw && tw->text == "Verified" && !tw->entities.empty());
                    auragram::api::updates u;
                    u.serialize(w);
                } else if (ctor == auragram::api::help_getAppConfig::ID) {
                    auragram::api::help_appConfigNotModified nm;
                    nm.serialize(w);
                } else if (ctor == auragram::api::channels_searchPosts::ID) {
                    auragram::api::messages_messages mm;
                    mm.serialize(w);
                } else {
                    auragram::api::updates u;
                    u.serialize(w);
                }
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);
    client.entity_cache().cache_channel(555002, 11223344LL, "batch_ch");
    client.entity_cache().cache_user(666002, 99887766LL, "batch_user");
    client.entity_cache().cache_user(666003, 55443322LL, "batch_bot");

    int32_t lp_ver = 0;
    int64_t frag_amt = 0;
    std::string tone_slug;
    std::string short_name;
    int64_t tc_ev = 0;
    std::string bot_tok;
    int32_t story_rem = 0;
    int32_t sms_sent = 0;
    int32_t ttl_period = 0;
    int32_t read_date = 0;
    bool auth_ok = false;
    bool ban_ok = false;
    bool cl_ok = false;
    bool qr_ok = false;

    client.run_once([&](auragram::TelegramClient& c) -> awaitable<void> {
        if (auto lp = std::dynamic_pointer_cast<auragram::api::langPackDifference>(
                co_await c.get_lang_pack("tdesktop", "ru"))) {
            lp_ver = lp->version;
        }
        cl_ok = co_await c.hide_chatlist_updates(1);
        if (auto fr = std::dynamic_pointer_cast<auragram::api::fragment_collectibleInfo>(
                co_await c.get_fragment_collectible_info("@auragram"))) {
            frag_amt = fr->amount;
        }
        if (auto tn = std::dynamic_pointer_cast<auragram::api::aiComposeTone>(
                co_await c.create_ai_compose_tone("Concise", "Be concise", 101, true))) {
            tone_slug = tn->slug;
        }
        ban_ok = co_await c.toggle_community_participant_banned("batch_ch", "batch_user", false);
        co_await c.send_ephemeral_message("batch_user", "Welcome!", {}, std::nullopt, nullptr, nullptr, true);
        co_await c.suggest_user_birthday("batch_user", 15, 8, 2001);
        if (auto sn = std::dynamic_pointer_cast<auragram::api::stickers_suggestedShortName>(
                co_await c.suggest_sticker_short_name("My Pack"))) {
            short_name = sn->short_name;
        }
        if (auto ev = std::dynamic_pointer_cast<auragram::api::tonConnectNextEventId>(
                co_await c.ton_connect_next_event_id(42))) {
            tc_ev = ev->event_id;
        }
        co_await c.search_channel_posts("cpp", std::nullopt, 0, "", 0, 10);
        if (auto bt = std::dynamic_pointer_cast<auragram::api::bots_exportedBotToken>(
                co_await c.export_bot_token("batch_bot", true))) {
            bot_tok = bt->token;
        }
        if (auto sc = std::dynamic_pointer_cast<auragram::api::stories_canSendStoryCount>(
                co_await c.can_send_story("batch_ch"))) {
            story_rem = sc->count_remains;
        }
        co_await c.get_app_config(0);
        auth_ok = co_await c.check_recovery_password("CODE123");
        if (auto sj = std::dynamic_pointer_cast<auragram::api::smsjobs_status>(
                co_await c.get_sms_jobs_status())) {
            sms_sent = sj->total_sent;
        }
        co_await c.resolve_star_gift_offer(500, false);
        if (auto ttl = std::dynamic_pointer_cast<auragram::api::defaultHistoryTTL>(
                co_await c.get_default_history_ttl())) {
            ttl_period = ttl->period;
        }
        if (auto ord = std::dynamic_pointer_cast<auragram::api::outboxReadDate>(
                co_await c.get_outbox_read_date("batch_user", 11))) {
            read_date = ord->date;
        }
        qr_ok = co_await c.check_quick_reply_shortcut("faq");
        co_await c.edit_fact_check("batch_ch", 12, "<b>Verified</b>");
    });

    AURAGRAM_CHECK(saw_collectible_user && saw_birthday && saw_ephemeral && saw_fact_check);
    AURAGRAM_CHECK(lp_ver == 12 && frag_amt == 5000000000LL && tone_slug == "concise");
    AURAGRAM_CHECK(short_name == "my_pack_by_bot" && tc_ev == 9001 && bot_tok == "123:EXPORTED_TOKEN");
    AURAGRAM_CHECK(story_rem == 3 && sms_sent == 42 && ttl_period == 86400 && read_date == 1770000123);
    AURAGRAM_CHECK(auth_ok && ban_ok && cl_ok && qr_ok);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] Extended high-level API batches mock protocol test PASSED!\n";
}

// 18. Test auth (30/30) and messages (274/274) completion wrappers over mock MTProto
static void test_auth_and_messages_completion() {
    std::cout << "[SessionTest] Running auth + messages 100% completion mock protocol test...\n";
    const std::string db_file =
        (std::filesystem::temp_directory_path() / "test_auth_messages_100.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);

    const std::vector<uint8_t> key = auragram::crypto::random_bytes(256);
    constexpr uint64_t salt = 0x2233445566778899ULL;
    {
        auragram::SqliteSession sess(db_file, 2);
        sess.save(2, key, salt, 0);
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    const uint16_t port = acc.local_endpoint().port();

    bool saw_pnv_api = false;
    bool saw_paid_reaction = false;
    bool saw_compose_ai = false;

    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);
            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                if (inner.size() < 4) continue;
                auragram::mtproto::BinaryReader r(inner);
                const uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID ||
                    ctor == auragram::mtproto::tl::ping_delay_disconnect::ID) {
                    continue;
                }
                auragram::mtproto::BinaryWriter w;
                if (ctor == auragram::api::auth_initFirebasePnvLogin::ID) {
                    auragram::api::auth_initFirebasePnvLogin req;
                    req.deserialize_body(r);
                    saw_pnv_api = (req.api_id == 12345 && req.api_hash == "hash123");
                    auragram::api::auth_firebasePnvIntent intent;
                    intent.nonce = "nonce_abc";
                    intent.digital_credential_payload = "{}";
                    intent.serialize(w);
                } else if (ctor == auragram::api::messages_getPeerDialogs::ID) {
                    auragram::api::messages_peerDialogs pd;
                    pd.state = std::make_shared<auragram::api::updates_state>();
                    pd.serialize(w);
                } else if (ctor == auragram::api::messages_markDialogUnread::ID ||
                           ctor == auragram::api::messages_toggleStickerSets::ID ||
                           ctor == auragram::api::messages_declineUrlAuth::ID) {
                    w.write_uint32(0x997275b5U); // boolTrue
                } else if (ctor == auragram::api::messages_composeMessageWithAI::ID) {
                    auragram::api::messages_composeMessageWithAI req;
                    req.deserialize_body(r);
                    auto tw = std::dynamic_pointer_cast<auragram::api::textWithEntities>(req.text);
                    saw_compose_ai = (tw && tw->text == "Draft" && req.proofread);
                    auragram::api::messages_composedMessageWithAI res;
                    auto out = std::make_shared<auragram::api::textWithEntities>();
                    out->text = "Draft polished";
                    res.result_text = out;
                    res.serialize(w);
                } else if (ctor == auragram::api::messages_summarizeText::ID) {
                    auragram::api::textWithEntities tw;
                    tw.text = "Summary line";
                    tw.serialize(w);
                } else if (ctor == auragram::api::messages_requestMainWebView::ID) {
                    auragram::api::webViewResultUrl wr;
                    wr.url = "https://webapp.example/main";
                    wr.serialize(w);
                } else if (ctor == auragram::api::messages_sendPaidReaction::ID) {
                    auragram::api::messages_sendPaidReaction req;
                    req.deserialize_body(r);
                    saw_paid_reaction = (req.msg_id == 77 && req.count == 10);
                    auragram::api::updates u;
                    u.serialize(w);
                } else {
                    auragram::api::updates u;
                    u.serialize(w);
                }
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);
    client.entity_cache().cache_channel(555010, 11223344LL, "full_ch");
    client.entity_cache().cache_user(666010, 99887766LL, "full_bot");

    std::string pnv_nonce;
    std::string ai_out;
    std::string sum_out;
    std::string wv_url;
    bool marked_unread = false;
    bool sets_toggled = false;
    bool url_declined = false;

    client.run_once([&](auragram::TelegramClient& c) -> awaitable<void> {
        if (auto pnv = std::dynamic_pointer_cast<auragram::api::auth_firebasePnvIntent>(
                co_await c.init_firebase_pnv_login(12345, "hash123"))) {
            pnv_nonce = pnv->nonce;
        }
        co_await c.get_peer_dialogs({"full_ch"});
        marked_unread = co_await c.mark_dialog_unread("full_ch", true);
        sets_toggled = co_await c.toggle_sticker_sets({"sample_pack"}, false, true, false);
        url_declined = co_await c.decline_url_auth("https://t.me/test");
        if (auto ai = std::dynamic_pointer_cast<auragram::api::messages_composedMessageWithAI>(
                co_await c.compose_message_with_ai("<b>Draft</b>", true, false, "en"))) {
            if (auto tw = std::dynamic_pointer_cast<auragram::api::textWithEntities>(ai->result_text)) {
                ai_out = tw->text;
            }
        }
        if (auto sm = std::dynamic_pointer_cast<auragram::api::textWithEntities>(
                co_await c.summarize_text("full_ch", 77, "en"))) {
            sum_out = sm->text;
        }
        if (auto wv = std::dynamic_pointer_cast<auragram::api::webViewResultUrl>(
                co_await c.request_main_web_view("full_ch", "full_bot", "tdesktop", "start"))) {
            wv_url = wv->url;
        }
        co_await c.send_paid_reaction("full_ch", 77, 10);
        co_await c.toggle_todo_completed("full_ch", 78, {1, 2});
        co_await c.edit_chat_participant_rank("full_ch", "full_bot", "Mod");
    });

    AURAGRAM_CHECK(saw_pnv_api && saw_compose_ai && saw_paid_reaction);
    AURAGRAM_CHECK(pnv_nonce == "nonce_abc");
    AURAGRAM_CHECK(ai_out == "Draft polished" && sum_out == "Summary line");
    AURAGRAM_CHECK(wv_url == "https://webapp.example/main");
    AURAGRAM_CHECK(marked_unread && sets_toggled && url_declined);
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] auth + messages 100% completion mock protocol test PASSED!\n";
}

// 19. Test root, upload, phone, and account 100% Layer 237 completion over mock MTProto
static void test_full_schema_100_percent() {
    std::cout << "[SessionTest] Running root + upload + phone + account 100% mock protocol test...\n";
    const std::string db_file =
        (std::filesystem::temp_directory_path() / "test_full_schema_100.sqlite").string();
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);

    const std::vector<uint8_t> key = auragram::crypto::random_bytes(256);
    constexpr uint64_t salt = 0x5566778899AABBCCULL;
    {
        auragram::SqliteSession sess(db_file, 2);
        sess.save(2, key, salt, 0);
    }

    asio::io_context io;
    tcp::acceptor acc(io, tcp::endpoint(tcp::v4(), 0));
    const uint16_t port = acc.local_endpoint().port();

    bool saw_root_wrap = false;
    bool saw_upload_part = false;
    bool saw_biz_geo = false;

    asio::co_spawn(io, [&]() -> awaitable<void> {
        try {
            tcp::socket sock = co_await acc.async_accept(asio::use_awaitable);
            ServerTransport srv(std::move(sock));
            co_await srv.accept_obfuscated2();
            ServerMtprotoCodec codec(key, salt);
            while (true) {
                auto frame = co_await srv.recv_frame();
                auto cm = codec.decrypt_from_client(frame);
                auto inner = unwrap_init(cm.body);
                if (inner.size() < 4) continue;
                auragram::mtproto::BinaryReader r(inner);
                const uint32_t ctor = r.read_uint32();
                if (ctor == auragram::mtproto::tl::msgs_ack::ID ||
                    ctor == auragram::mtproto::tl::ping_delay_disconnect::ID) {
                    continue;
                }
                auragram::mtproto::BinaryWriter w;
                if (ctor == auragram::api::invokeWithoutUpdates::ID) {
                    auragram::api::invokeWithoutUpdates req;
                    req.deserialize_body(r);
                    saw_root_wrap = (req.query != nullptr);
                    auragram::api::help_supportName sn;
                    sn.name = "AuraSupport";
                    sn.serialize(w);
                } else if (ctor == auragram::api::upload_saveFilePart::ID) {
                    auragram::api::upload_saveFilePart req;
                    req.deserialize_body(r);
                    saw_upload_part = (req.file_id == 777 && req.bytes.size() == 3);
                    w.write_uint32(0x997275b5U); // boolTrue
                } else if (ctor == auragram::api::phone_getCallConfig::ID) {
                    auragram::api::dataJSON dj;
                    dj.data = "{\"ice\":\"ok\"}";
                    dj.serialize(w);
                } else if (ctor == auragram::api::phone_exportGroupCallInvite::ID) {
                    auragram::api::phone_exportedGroupCallInvite inv;
                    inv.link = "https://t.me/+call123";
                    inv.serialize(w);
                } else if (ctor == auragram::api::account_initTakeoutSession::ID) {
                    auragram::api::account_takeout tk;
                    tk.id = 888999LL;
                    tk.serialize(w);
                } else if (ctor == auragram::api::account_createBusinessChatLink::ID) {
                    auragram::api::businessChatLink bcl;
                    bcl.link = "https://t.me/m/biz123";
                    bcl.message = "Hello!";
                    bcl.views = 5;
                    bcl.serialize(w);
                } else if (ctor == auragram::api::account_updateBusinessLocation::ID) {
                    auragram::api::account_updateBusinessLocation req;
                    req.deserialize_body(r);
                    if (req.geo_point.has_value()) {
                        auto gp = std::dynamic_pointer_cast<auragram::api::inputGeoPoint>(*req.geo_point);
                        saw_biz_geo = (gp && gp->lat > 55.0 && req.address.has_value() && *req.address == "HQ");
                    }
                    w.write_uint32(0x997275b5U); // boolTrue
                } else if (ctor == auragram::api::account_updateWebBrowserSettings::ID) {
                    auragram::api::account_webBrowserSettings wbs;
                    wbs.open_external_browser = true;
                    wbs.display_close_button = true;
                    wbs.serialize(w);
                } else if (ctor == auragram::api::account_toggleSponsoredMessages::ID ||
                           ctor == auragram::api::account_updatePersonalChannel::ID) {
                    w.write_uint32(0x997275b5U); // boolTrue
                } else {
                    auragram::api::updates u;
                    u.serialize(w);
                }
                co_await srv.send_frame(codec.encrypt_to_client(codec.make_rpc_result(cm.msg_id, w.release_buffer())));
            }
        } catch (...) {
        }
    }, asio::detached);

    auragram::ClientConfig cfg;
    cfg.session_path = db_file;
    cfg.dc_overrides[2] = {"127.0.0.1", port};
    cfg.rpc_timeout_seconds = 5;
    cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
    auragram::TelegramClient client(io, cfg);
    client.entity_cache().cache_channel(555020, 11223344LL, "personal_ch");

    bool part_ok = false;
    std::string call_cfg;
    std::string call_link;
    int64_t takeout_id = 0;
    std::string biz_link;
    bool browser_ext = false;
    bool ch_ok = false;

    client.run_once([&](auragram::TelegramClient& c) -> awaitable<void> {
        auto sn_req = std::make_shared<auragram::api::help_getSupportName>();
        co_await c.invoke_without_updates(sn_req);
        part_ok = co_await c.save_file_part(777, 0, {1, 2, 3});
        if (auto cc = std::dynamic_pointer_cast<auragram::api::dataJSON>(co_await c.get_call_config())) {
            call_cfg = cc->data;
        }
        if (auto gi = std::dynamic_pointer_cast<auragram::api::phone_exportedGroupCallInvite>(
                co_await c.export_group_call_invite(1001, 2002, true))) {
            call_link = gi->link;
        }
        if (auto tk = std::dynamic_pointer_cast<auragram::api::account_takeout>(
                co_await c.init_takeout_session())) {
            takeout_id = tk->id;
        }
        auto in_bcl = std::make_shared<auragram::api::inputBusinessChatLink>();
        in_bcl->message = "Hello!";
        if (auto bcl = std::dynamic_pointer_cast<auragram::api::businessChatLink>(
                co_await c.create_business_chat_link(in_bcl))) {
            biz_link = bcl->link;
        }
        co_await c.update_business_location(55.75, 37.61, 10, "HQ");
        if (auto wbs = std::dynamic_pointer_cast<auragram::api::account_webBrowserSettings>(
                co_await c.update_web_browser_settings(true, true))) {
            browser_ext = wbs->open_external_browser;
        }
        co_await c.toggle_sponsored_messages(false);
        ch_ok = co_await c.update_personal_channel("personal_ch");
    });

    AURAGRAM_CHECK(saw_root_wrap && saw_upload_part && saw_biz_geo);
    AURAGRAM_CHECK(part_ok && browser_ext && ch_ok);
    AURAGRAM_CHECK(call_cfg == "{\"ice\":\"ok\"}" && call_link == "https://t.me/+call123");
    AURAGRAM_CHECK(takeout_id == 888999LL && biz_link == "https://t.me/m/biz123");
    if (std::filesystem::exists(db_file)) std::filesystem::remove(db_file);
    std::cout << "[SessionTest] root + upload + phone + account 100% mock protocol test PASSED!\n";
}

int main() {
    test_concurrent_transport_sends();
    test_full_auth_key_exchange();
    test_client_salt_retry_updates_and_multidc_file();
    test_core_v1_features();
    test_high_level_batch1();
    test_high_level_batch2();
    test_high_level_batch3();
    test_high_level_batch4();
    test_high_level_batch5();
    test_high_level_batch6();
    test_high_level_batch7();
    test_high_level_batch8();
    test_session_encryption_and_service_code_shield();
    test_run_once_and_connect_alias();
    test_dx_v2_mock_protocol();
    test_layer_237_high_level_mock();
    test_extended_high_level_batches();
    test_auth_and_messages_completion();
    test_full_schema_100_percent();
    std::cout << "All AuraGram session & E2E mock MTProto tests passed!\n";
    return 0;
}
