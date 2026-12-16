#include <iostream>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/io_context.hpp>

#include "auragram/client.hpp"

using boost::asio::awaitable;

// Demonstrates Layer 237 high-level helpers and concise auragram::tl builders.
awaitable<void> showcase_layer237(auragram::TelegramClient& client) {
    // 1. Custom emoji reaction & channel profile tab using auragram::tl builders
    co_await client.set_default_reaction(auragram::tl::reaction("🔥"));
    co_await client.set_channel_main_profile_tab("@my_channel", auragram::tl::tab_gifts());

    // 2. StarGift price update & Feed query
    co_await client.update_star_gift_price(
        auragram::tl::saved_gift_slug("Rare-1"),
        auragram::tl::stars_amount(500));
    auto feed = co_await client.get_for_you_feed("", 20, true);
    (void)feed;

    // 3. TON Wallet state & staking info
    auto wallet = co_await client.get_wallet_state();
    auto staking = co_await client.get_wallet_staking_info();
    (void)wallet;
    (void)staking;

    // 4. AI Compose rewrite & text summarization
    auto ai = co_await client.compose_message_with_ai("<b>Rough draft</b>", /*proofread=*/true);
    (void)ai;
}

int main() {
    boost::asio::io_context io;
    auragram::ClientConfig cfg;
    cfg.api_id = 123456;
    cfg.api_hash = "example_hash";
    cfg.session_path = "showcase.sqlite";
    auragram::TelegramClient client(io, cfg);
    (void)&showcase_layer237;
    std::cout << "AuraGram Layer 237 example compiled cleanly.\n";
    return 0;
}
