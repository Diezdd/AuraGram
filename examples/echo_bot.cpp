#include <cstdlib>
#include <iostream>
#include <string>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/io_context.hpp>

#include "auragram/bot/router.hpp"
#include "auragram/bot/state_store.hpp"
#include "auragram/client.hpp"

using boost::asio::awaitable;

int main() {
    const char* api_id_env = std::getenv("TG_API_ID");
    const char* api_hash_env = std::getenv("TG_API_HASH");
    const char* bot_token_env = std::getenv("TG_BOT_TOKEN");
    if (!api_id_env || !api_hash_env || !bot_token_env) {
        std::cerr << "Set TG_API_ID, TG_API_HASH, and TG_BOT_TOKEN environment variables.\n";
        return 1;
    }

    boost::asio::io_context io;
    auragram::ClientConfig cfg;
    cfg.api_id = std::stoi(api_id_env);
    cfg.api_hash = api_hash_env;
    cfg.session_path = "echo_bot.sqlite";
    cfg.auto_reconnect = true;

    auragram::TelegramClient client(io, cfg);
    auragram::bot::Router router;
    router.enable_persistent_dedupe("echo_bot_dedupe.sqlite");
    router.require_private();

    router.command_ctx("start", [](const auragram::bot::BotContext& ctx, std::string_view) -> awaitable<void> {
        auragram::InlineKeyboard kb = {{
            auragram::InlineButton::callback("Ping", "act:ping", auragram::ButtonStyle::Primary),
            auragram::InlineButton::link("GitHub", "https://github.com/Diezdd/AuraGram")
        }};
        co_await ctx.reply_html("<b>AuraGram Bot</b> ready over direct MTProto.", std::move(kb));
    });

    router.callback_prefix_ctx("act:", [](const auragram::bot::BotContext& ctx, std::string_view tail) -> awaitable<void> {
        co_await ctx.answer("Clicked: " + std::string(tail));
        co_await ctx.edit_html("<b>Action:</b> <code>" + auragram::escape_html(tail) + "</code>");
    });

    router.attach(client);

    boost::asio::co_spawn(io, [&]() -> awaitable<void> {
        co_await client.start_bot(bot_token_env);
        co_await client.run_forever();
    }, boost::asio::detached);

    io.run();
    return 0;
}
