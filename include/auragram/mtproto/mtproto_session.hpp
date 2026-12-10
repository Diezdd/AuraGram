#pragma once

#include "auragram/crypto/crypto.hpp"
#include "auragram/mtproto/binary_reader.hpp"
#include "auragram/mtproto/binary_writer.hpp"
#include "auragram/mtproto/mtproto_types.hpp"
#include "auragram/net/tcp_transport.hpp"

#include <chrono>
#include <cstdint>
#include <set>
#include <stdexcept>
#include <vector>

#include <boost/asio/awaitable.hpp>

namespace auragram::mtproto {

using boost::asio::awaitable;

struct ReceivedPacket {
    uint64_t msg_id = 0;
    uint32_t seq_no = 0;
    std::vector<uint8_t> payload;
};

struct PreparedPacket {
    uint64_t msg_id = 0;
    uint32_t seq_no = 0;
    std::vector<uint8_t> wire_packet;
};

class MtprotoSession {
public:
    MtprotoSession(net::TcpTransport& transport,
                   std::vector<uint8_t> auth_key,
                   uint64_t server_salt,
                   int64_t time_offset = 0)
        : transport_(transport),
          auth_key_(std::move(auth_key)),
          server_salt_(server_salt),
          session_id_(crypto::random_uint64()),
          time_offset_(time_offset) {
        if (auth_key_.size() < 136) {
            throw std::invalid_argument("MtprotoSession: invalid auth_key size");
        }
        auto hash = crypto::sha1(auth_key_);
        auth_key_id_ = 0;
        for (int i = 0; i < 8; ++i) {
            auth_key_id_ |= (static_cast<uint64_t>(hash[12 + i]) << (i * 8));
        }
    }

    void set_server_salt(uint64_t new_salt) { server_salt_ = new_salt; }
    uint64_t server_salt() const { return server_salt_; }
    uint64_t session_id() const { return session_id_; }
    uint64_t auth_key_id() const { return auth_key_id_; }
    const std::vector<uint8_t>& get_auth_key() const { return auth_key_; }
    int64_t get_time_offset() const { return time_offset_; }

    void reset_session() {
        session_id_ = crypto::random_uint64();
        seq_no_ = 0;
        last_msg_id_ = 0;
        seen_recv_msg_ids_.clear();
        recv_msg_id_floor_ = 0;
    }

    void set_time_offset(int64_t offset) {
        const bool rewound = offset < time_offset_;
        time_offset_ = offset;
        if (rewound) {
            // Rewinding msg_id below last_msg_id_ requires a fresh session_id in MTProto
            reset_session();
        }
    }

    awaitable<uint64_t> send_ping_delay_disconnect(uint64_t ping_id, int32_t disconnect_delay) {
        tl::ping_delay_disconnect ping;
        ping.ping_id = static_cast<int64_t>(ping_id);
        ping.disconnect_delay = disconnect_delay;
        BinaryWriter w;
        ping.serialize(w);
        co_return co_await send_message(w.release_buffer(), false);
    }

    awaitable<uint64_t> send_msgs_ack(const std::vector<uint64_t>& msg_ids) {
        if (msg_ids.empty()) co_return 0;
        tl::msgs_ack ack;
        ack.msg_ids.reserve(msg_ids.size());
        for (uint64_t id : msg_ids) {
            ack.msg_ids.push_back(static_cast<int64_t>(id));
        }
        BinaryWriter w;
        ack.serialize(w);
        co_return co_await send_message(w.release_buffer(), false);
    }

    awaitable<uint64_t> send_get_future_salts(int32_t num = 64) {
        tl::get_future_salts req;
        req.num = num;
        BinaryWriter w;
        req.serialize(w);
        co_return co_await send_message(w.release_buffer(), false);
    }

    awaitable<uint64_t> send_destroy_session(uint64_t target_session_id) {
        BinaryWriter w;
        w.write_uint32(0xe7512126U); // destroy_session
        w.write_uint64(target_session_id);
        co_return co_await send_message(w.release_buffer(), false);
    }

    awaitable<std::vector<uint8_t>> send_ping(uint64_t ping_id) {
        co_await send_ping_only(ping_id);
        co_return co_await receive_message();
    }

    awaitable<uint64_t> send_ping_only(uint64_t ping_id) {
        BinaryWriter ping_writer;
        ping_writer.write_uint32(0x7abe77ecU); // ping
        ping_writer.write_uint64(ping_id);
        co_return co_await send_message(ping_writer.release_buffer(), false);
    }

    PreparedPacket prepare_message(const std::vector<uint8_t>& message_data, bool is_content_related) {
        const uint64_t msg_id = generate_msg_id();
        const uint32_t seq_no = get_seq_no(is_content_related);

        BinaryWriter plaintext;
        plaintext.write_uint64(server_salt_);
        plaintext.write_uint64(session_id_);
        plaintext.write_uint64(msg_id);
        plaintext.write_uint32(seq_no);
        plaintext.write_int32(static_cast<int32_t>(message_data.size()));
        plaintext.write_raw(message_data);

        std::vector<uint8_t> pt_buf = plaintext.release_buffer();

        // MTProto 2.0 padding: 12..1024 bytes so total is multiple of 16
        size_t pad_len = 16 - (pt_buf.size() % 16);
        if (pad_len < 12) {
            pad_len += 16;
        }
        const auto pad = crypto::random_bytes(pad_len);
        pt_buf.insert(pt_buf.end(), pad.begin(), pad.end());

        const auto msg_key = compute_msg_key(pt_buf, 0);
        const auto [aes_key, aes_iv] = compute_aes_key_iv(msg_key, 0);
        std::vector<uint8_t> encrypted = crypto::aes_ige_encrypt(pt_buf, aes_key, aes_iv);

        BinaryWriter final_writer;
        final_writer.write_uint64(auth_key_id_);
        final_writer.write_raw(msg_key);
        final_writer.write_raw(encrypted);

        return PreparedPacket{msg_id, seq_no, final_writer.release_buffer()};
    }

    awaitable<uint64_t> send_message(const std::vector<uint8_t>& message_data, bool is_content_related) {
        auto prep = prepare_message(message_data, is_content_related);
        co_await transport_.send(prep.wire_packet);
        co_return prep.msg_id;
    }

    awaitable<ReceivedPacket> receive_packet() {
        auto msg = co_await transport_.receive();
        BinaryReader reader(std::move(msg));

        if (reader.remaining() < 24) {
            throw std::runtime_error("MtprotoSession: incoming packet too short");
        }
        const uint64_t recv_auth_key_id = reader.read_uint64();
        if (recv_auth_key_id != auth_key_id_) {
            throw std::runtime_error("MtprotoSession: auth_key_id mismatch");
        }

        const auto msg_key = reader.read_raw(16);
        const auto encrypted = reader.read_bytes_remaining();
        if (encrypted.size() < 48 || (encrypted.size() % 16) != 0) {
            throw std::runtime_error("MtprotoSession: invalid encrypted payload size");
        }

        const auto [aes_key, aes_iv] = compute_aes_key_iv(msg_key, 8);
        std::vector<uint8_t> decrypted = crypto::aes_ige_decrypt(encrypted, aes_key, aes_iv);

        const auto computed_msg_key = compute_msg_key(decrypted, 8);
        if (computed_msg_key != msg_key) {
            throw std::runtime_error("MtprotoSession: message key verification failed");
        }

        BinaryReader pt_reader(std::move(decrypted));
        (void)pt_reader.read_uint64(); // server_salt (server echoes current/recent salt)
        const uint64_t recv_session_id = pt_reader.read_uint64();
        if (recv_session_id != session_id_) {
            throw std::runtime_error("MtprotoSession: session_id mismatch");
        }
        const uint64_t recv_msg_id = pt_reader.read_uint64();
        if ((recv_msg_id & 1ULL) == 0) {
            throw std::runtime_error("MtprotoSession: server msg_id must be odd");
        }
        if (recv_msg_id <= recv_msg_id_floor_ || seen_recv_msg_ids_.contains(recv_msg_id)) {
            throw std::runtime_error("MtprotoSession: duplicate or replayed server msg_id");
        }
        const uint32_t recv_seq_no = pt_reader.read_uint32();
        const uint32_t msg_len = pt_reader.read_uint32();

        const size_t total_decrypted = pt_reader.size();
        if (static_cast<size_t>(msg_len) + 32 > total_decrypted) {
            throw std::runtime_error("MtprotoSession: message_data_length exceeds payload size");
        }
        const size_t padding_len = total_decrypted - (32 + static_cast<size_t>(msg_len));
        if (padding_len < 12 || padding_len > 1024) {
            throw std::runtime_error("MtprotoSession: invalid MTProto 2.0 padding length");
        }

        seen_recv_msg_ids_.insert(recv_msg_id);
        if (seen_recv_msg_ids_.size() > 4096) {
            recv_msg_id_floor_ = *seen_recv_msg_ids_.begin();
            seen_recv_msg_ids_.erase(seen_recv_msg_ids_.begin());
        }

        ReceivedPacket pkt;
        pkt.msg_id = recv_msg_id;
        pkt.seq_no = recv_seq_no;
        pkt.payload = pt_reader.read_raw(msg_len);
        co_return pkt;
    }

    awaitable<std::vector<uint8_t>> receive_message() {
        auto pkt = co_await receive_packet();
        co_return pkt.payload;
    }

private:
    net::TcpTransport& transport_;
    std::vector<uint8_t> auth_key_;
    uint64_t auth_key_id_{0};
    uint64_t server_salt_{0};
    uint64_t session_id_{0};
    uint32_t seq_no_{0};
    uint64_t last_msg_id_{0};
    int64_t time_offset_{0};
    std::set<uint64_t> seen_recv_msg_ids_;
    uint64_t recv_msg_id_floor_{0};

    uint64_t generate_msg_id() {
        const auto now = std::chrono::system_clock::now().time_since_epoch();
        const auto duration_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();

        const int64_t unix_time_sec = (duration_ns / 1000000000LL) + time_offset_;
        const int64_t unix_time_frac = duration_ns % 1000000000LL;

        uint64_t msg_id = (static_cast<uint64_t>(unix_time_sec) << 32) |
                          ((static_cast<uint64_t>(unix_time_frac) * (1ULL << 32)) / 1000000000ULL);

        if (msg_id <= last_msg_id_) {
            msg_id = last_msg_id_ + 4;
        }
        const uint64_t remainder = msg_id % 4;
        if (remainder != 0) {
            msg_id += (4 - remainder);
        }

        last_msg_id_ = msg_id;
        return msg_id;
    }

    uint32_t get_seq_no(bool is_content_related) {
        uint32_t res = seq_no_ * 2;
        if (is_content_related) {
            res += 1;
            ++seq_no_;
        }
        return res;
    }

    std::vector<uint8_t> compute_msg_key(const std::vector<uint8_t>& plaintext_with_padding, int x) const {
        auto hash = crypto::sha256_pair(
            std::span<const uint8_t>(auth_key_.data() + 88 + x, 32),
            std::span<const uint8_t>(plaintext_with_padding.data(), plaintext_with_padding.size()));
        return std::vector<uint8_t>(hash.begin() + 8, hash.begin() + 24);
    }

    std::pair<std::vector<uint8_t>, std::vector<uint8_t>> compute_aes_key_iv(
        const std::vector<uint8_t>& msg_key,
        int x) const {
        auto sha256_a = crypto::sha256_pair(
            std::span<const uint8_t>(msg_key.data(), msg_key.size()),
            std::span<const uint8_t>(auth_key_.data() + x, 36));
        auto sha256_b = crypto::sha256_pair(
            std::span<const uint8_t>(auth_key_.data() + 40 + x, 36),
            std::span<const uint8_t>(msg_key.data(), msg_key.size()));

        std::vector<uint8_t> aes_key;
        aes_key.reserve(32);
        aes_key.insert(aes_key.end(), sha256_a.begin(), sha256_a.begin() + 8);
        aes_key.insert(aes_key.end(), sha256_b.begin() + 8, sha256_b.begin() + 24);
        aes_key.insert(aes_key.end(), sha256_a.begin() + 24, sha256_a.begin() + 32);

        std::vector<uint8_t> aes_iv;
        aes_iv.reserve(32);
        aes_iv.insert(aes_iv.end(), sha256_b.begin(), sha256_b.begin() + 8);
        aes_iv.insert(aes_iv.end(), sha256_a.begin() + 8, sha256_a.begin() + 24);
        aes_iv.insert(aes_iv.end(), sha256_b.begin() + 24, sha256_b.begin() + 32);

        return {std::move(aes_key), std::move(aes_iv)};
    }
};

} // namespace auragram::mtproto
