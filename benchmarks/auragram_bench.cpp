#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <boost/asio/io_context.hpp>

#include "auragram/api/types.hpp"
#include "auragram/client.hpp"
#include "auragram/crypto/crypto.hpp"
#include "auragram/mtproto/binary_reader.hpp"
#include "auragram/mtproto/binary_writer.hpp"
#include "auragram/mtproto/mtproto_session.hpp"
#include "auragram/net/tcp_transport.hpp"

namespace {

std::shared_ptr<auragram::api::message> make_sample_message() {
    auto msg = std::make_shared<auragram::api::message>();
    msg->id = 42001;
    msg->date = 1797426000;
    msg->message = "AuraGram benchmark message with entity and inline button.";

    auto peer = std::make_shared<auragram::api::peerUser>();
    peer->user_id = 100200300LL;
    msg->peer_id = peer;

    auto bold = std::make_shared<auragram::api::messageEntityBold>();
    bold->offset = 0;
    bold->length = 8;
    msg->entities = std::vector<std::shared_ptr<auragram::api::IMessageEntity>>{bold};
    return msg;
}

template <typename Fn>
void run_bench(const char* name, size_t iters, Fn&& fn) {
    for (size_t i = 0; i < std::min<size_t>(iters / 10 + 1, 100); ++i) {
        fn();
    }
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < iters; ++i) {
        fn();
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double secs = std::chrono::duration<double>(t1 - t0).count();
    const double ops_per_sec = secs > 0.0 ? static_cast<double>(iters) / secs : 0.0;
    const double us_per_op = iters > 0 ? (secs * 1e6) / static_cast<double>(iters) : 0.0;

    std::cout << std::left << std::setw(34) << name
              << " | iters=" << std::setw(7) << iters
              << " | " << std::fixed << std::setprecision(1) << std::setw(10) << ops_per_sec << " ops/s"
              << " | " << std::setprecision(2) << us_per_op << " us/op\n";
}

} // namespace

int main(int argc, char** argv) {
    const bool smoke = (argc >= 2 && std::string(argv[1]) == "--smoke");
    const size_t cold_iters = smoke ? 10 : 100;
    const size_t tl_iters = smoke ? 2000 : 100000;
    const size_t mtp_iters = smoke ? 1000 : 50000;

    std::cout << "AuraGram Microbenchmarks (" << (smoke ? "smoke" : "full") << ")\n";
    std::cout << "--------------------------------------------------------------------------\n";

    // 1. Cold start + SQLite DB init
    const auto tmp_db = std::filesystem::temp_directory_path() / "auragram_bench_cold.sqlite";
    std::filesystem::remove(tmp_db);
    {
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i < cold_iters; ++i) {
            boost::asio::io_context io;
            auragram::ClientConfig cfg;
            cfg.session_path = tmp_db.string();
            cfg.log_handler = [](auragram::LogLevel, const std::string&) {};
            auragram::TelegramClient client(io, cfg);
            (void)client.entity_cache();
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count() /
                          static_cast<double>(cold_iters);
        std::cout << std::left << std::setw(34) << "Cold start + SQLite init"
                  << " | iters=" << std::setw(7) << cold_iters
                  << " | " << std::fixed << std::setprecision(2) << ms << " ms/client\n";
    }
    std::filesystem::remove(tmp_db);

    // 2. TL Serialize
    auto sample = make_sample_message();
    volatile size_t sink = 0;
    run_bench("TL serialize (api::message)", tl_iters, [&]() {
        auragram::mtproto::BinaryWriter w;
        sample->serialize(w);
        auto buf = w.release_buffer();
        sink += buf.size();
    });

    // 3. TL Deserialize
    auragram::mtproto::BinaryWriter wire_w;
    sample->serialize(wire_w);
    const std::vector<uint8_t> encoded_msg = wire_w.release_buffer();
    run_bench("TL deserialize (api::message)", tl_iters, [&]() {
        auragram::mtproto::BinaryReader r(encoded_msg);
        auto decoded = auragram::api::deserialize_as<auragram::api::message>(r);
        sink += static_cast<size_t>(decoded->id);
    });

    // 4. MTProto 2.0 KDF + SHA-256 + AES-256-IGE frame encryption
    boost::asio::io_context io;
    auragram::net::TcpTransport transport(io);
    const std::vector<uint8_t> auth_key = auragram::crypto::random_bytes(256);
    auragram::mtproto::MtprotoSession mtp_sess(transport, auth_key, 0x1122334455667788ULL);
    run_bench("MTProto 2.0 KDF+AES-256-IGE", mtp_iters, [&]() {
        auto pkt = mtp_sess.prepare_message(encoded_msg, true);
        sink += pkt.wire_packet.size();
    });

    (void)sink;
    return 0;
}
