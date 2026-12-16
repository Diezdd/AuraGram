#include <cstdlib>
#include <iostream>
#include <string>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/io_context.hpp>

#include "auragram/client.hpp"

using boost::asio::awaitable;

int main() {
    const char* api_id_env = std::getenv("TG_API_ID");
    const char* api_hash_env = std::getenv("TG_API_HASH");
    const char* phone_env = std::getenv("TG_PHONE");
    if (!api_id_env || !api_hash_env || !phone_env) {
        std::cerr << "Set TG_API_ID, TG_API_HASH, and TG_PHONE environment variables.\n";
        return 1;
    }

    boost::asio::io_context io;
    auragram::ClientConfig cfg;
    cfg.api_id = std::stoi(api_id_env);
    cfg.api_hash = api_hash_env;
    cfg.session_path = "userbot_secure.sqlite";
    cfg.session_key = "replace-with-strong-local-secret";
    cfg.bind_session_to_machine = true;
    cfg.block_service_codes = true;
    cfg.auto_reconnect = true;

    auragram::TelegramClient client(io, cfg);

    client.on_new_message([&](const auragram::MessageEvent& ev) {
        if (!ev.out) return;
        if (ev.text == ".ping") {
            boost::asio::co_spawn(io, client.reply_to(ev, "pong!"), boost::asio::detached);
        }
    });

    boost::asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.start(
            phone_env,
            []() { std::string code; std::cout << "Code: "; std::cin >> code; return code; },
            []() { std::string pass; std::cout << "2FA: "; std::cin >> pass; return pass; });
        co_await client.run_forever();
    }, boost::asio::detached);

    io.run();
    return 0;
}
