#include <cstdlib>
#ifndef AURAGRAM_CHECK
#define AURAGRAM_CHECK(expr) do { if (!(expr)) { std::cerr << "AURAGRAM_CHECK failed at " << __FILE__ << ":" << __LINE__ << ": " #expr "\n"; std::abort(); } } while(0)
#endif

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/use_future.hpp>

#include "auragram/bot/formatting.hpp"
#include "auragram/bot/router.hpp"
#include "auragram/bot/state_store.hpp"
#include "auragram/client.hpp"
#include "auragram/storage/entity_cache.hpp"

int main() {
    // 1. HTML parsing with UTF-16 surrogate pairs (emoji) + custom emoji + links + entities
    {
        std::string html =
            "<tg-emoji emoji-id=\"5350460637182993292\">🎯</tg-emoji> "
            "<b>Привет</b>, <i>мир</i> &amp; <a href=\"https://t.me/test\">ссылка</a> "
            "<code>1 &lt; 2</code> <tg-spoiler>secret</tg-spoiler>";
        auto parsed = auragram::parse_html(html);
        AURAGRAM_CHECK(parsed.text == "🎯 Привет, мир & ссылка 1 < 2 secret");
        AURAGRAM_CHECK(parsed.entities.size() == 6);

        auto ce = std::dynamic_pointer_cast<auragram::api::messageEntityCustomEmoji>(parsed.entities[0]);
        AURAGRAM_CHECK(ce && ce->offset == 0 && ce->length == 2 && ce->document_id == 5350460637182993292LL);

        auto bold = std::dynamic_pointer_cast<auragram::api::messageEntityBold>(parsed.entities[1]);
        AURAGRAM_CHECK(bold && bold->offset == 3 && bold->length == 6);

        auto url = std::dynamic_pointer_cast<auragram::api::messageEntityTextUrl>(parsed.entities[3]);
        AURAGRAM_CHECK(url && url->url == "https://t.me/test");

        // HTML entities in href, <span class="tg-spoiler">, <br>, and numeric codepoints
        auto p2 = auragram::parse_html(
            "<a href=\"https://example.com?a=1&amp;b=2\">link</a><br/>"
            "<span class=\"tg-spoiler\">hidden</span> &#x1F600;");
        AURAGRAM_CHECK(p2.text == "link\nhidden 😀");
        auto u2 = std::dynamic_pointer_cast<auragram::api::messageEntityTextUrl>(p2.entities[0]);
        AURAGRAM_CHECK(u2 && u2->url == "https://example.com?a=1&b=2");
        auto sp2 = std::dynamic_pointer_cast<auragram::api::messageEntitySpoiler>(p2.entities[1]);
        AURAGRAM_CHECK(sp2 && sp2->offset == 5 && sp2->length == 6);
    }

    // 2. SentMessage extraction from updates & updateShortSentMessage
    {
        auto u = std::make_shared<auragram::api::updates>();
        u->date = 1700000000;
        auto mid = std::make_shared<auragram::api::updateMessageID>();
        mid->id = 42;
        u->updates.push_back(mid);
        auto sent = auragram::extract_sent_message(u);
        AURAGRAM_CHECK(sent.message_id == 42 && sent.date == 1700000000);

        auto usm = std::make_shared<auragram::api::updateShortSentMessage>();
        usm->id = 77;
        usm->date = 1700000123;
        auto sent2 = auragram::extract_sent_message(usm);
        AURAGRAM_CHECK(sent2.message_id == 77 && sent2.date == 1700000123);
    }

    // 3. InlineButton aggregate + factory helpers
    {
        auragram::InlineButton cb_agg{"Play", "mode:play"};
        auto cb_fac = auragram::InlineButton::callback("Stop", "stop");
        auto url_fac = auragram::InlineButton::link("Open", "https://t.me/Combat_training_game");
        AURAGRAM_CHECK(cb_agg.text == "Play" && cb_agg.data == "mode:play" && cb_agg.url.empty());
        AURAGRAM_CHECK(cb_fac.text == "Stop" && cb_fac.data == "stop" && cb_fac.url.empty());
        AURAGRAM_CHECK(url_fac.text == "Open" && url_fac.data.empty() && url_fac.url == "https://t.me/Combat_training_game");
    }

    // 4. MediaItem descriptor inference
    {
        auto v = auragram::MediaItem::video({1, 2, 3}, "clip.mp4", 12.5);
        AURAGRAM_CHECK(v.resolved_type() == auragram::MediaType::Video && v.resolved_mime() == "video/mp4");
        auto p = auragram::MediaItem::from_bytes({4, 5}, "pic.png");
        AURAGRAM_CHECK(p.resolved_type() == auragram::MediaType::Photo && p.resolved_mime() == "image/png");
    }

    // 5. Bot & Userbot Router command, prefix, outgoing & regex dispatching
    {
        boost::asio::io_context io;
        auragram::bot::Router router;
        router.set_bot_username("Combat_training_game");

        std::string seen_args;
        std::string seen_cb;
        bool fallback_hit = false;

        router.command("start", [&](const auragram::MessageEvent&, std::string_view args) -> boost::asio::awaitable<void> {
            seen_args = std::string(args);
            co_return;
        });
        router.callback_exact("ping", [&](const auragram::CallbackQueryEvent& cb) -> boost::asio::awaitable<void> {
            seen_cb = "exact:" + cb.data;
            co_return;
        });
        router.callback_prefix("vote:", [&](const auragram::CallbackQueryEvent& cb) -> boost::asio::awaitable<void> {
            seen_cb = "prefix:" + cb.data;
            co_return;
        });
        router.on_message([&](const auragram::MessageEvent&) -> boost::asio::awaitable<void> {
            fallback_hit = true;
            co_return;
        });

        auragram::MessageEvent ev1;
        ev1.text = "/start@Combat_training_game duel_123";
        auto f1 = boost::asio::co_spawn(io, router.dispatch_message(ev1), boost::asio::use_future);

        auragram::MessageEvent ev_other;
        ev_other.text = "/start@OtherBot duel_999";
        auto f_other = boost::asio::co_spawn(io, router.dispatch_message(ev_other), boost::asio::use_future);

        auragram::CallbackQueryEvent cb1;
        cb1.data = "vote:slot2";
        auto f2 = boost::asio::co_spawn(io, router.dispatch_callback(cb1), boost::asio::use_future);

        // Userbot mode: prefix ".", only_outgoing, regex watcher
        auragram::bot::Router urouter;
        urouter.set_prefixes({"."});
        urouter.set_only_outgoing(true);
        std::string tt_match;
        urouter.on_regex(R"(https?://vt\.tiktok\.com/\S+)", [&](const auragram::MessageEvent&, const std::smatch& m) -> boost::asio::awaitable<void> {
            tt_match = m[0].str();
            co_return;
        });

        auragram::MessageEvent ev_in;
        ev_in.out = false;
        ev_in.text = "https://vt.tiktok.com/ZSsQqo3Ly/";
        auto f_in = boost::asio::co_spawn(io, urouter.dispatch_message(ev_in), boost::asio::use_future);

        auragram::MessageEvent ev_out;
        ev_out.out = true;
        ev_out.msg_id = 101;
        ev_out.text = "https://vt.tiktok.com/ZSsQqo3Ly/";
        auto f_out = boost::asio::co_spawn(io, urouter.dispatch_message(ev_out), boost::asio::use_future);

        io.run();
        AURAGRAM_CHECK(f1.get() == true);
        AURAGRAM_CHECK(seen_args == "duel_123");
        AURAGRAM_CHECK(f_other.get() == false);
        AURAGRAM_CHECK(!fallback_hit);
        AURAGRAM_CHECK(f2.get() == true);
        AURAGRAM_CHECK(seen_cb == "prefix:vote:slot2");
        AURAGRAM_CHECK(f_in.get() == false);
        AURAGRAM_CHECK(f_out.get() == true);
        AURAGRAM_CHECK(tt_match == "https://vt.tiktok.com/ZSsQqo3Ly/");
    }

    // 6. parse_html edge cases: unclosed tags, attr word boundaries, trailing trim, clamp, split_parsed_text
    {
        auto p_unclosed = auragram::parse_html("  <b>Hello <i>world   \n\t");
        AURAGRAM_CHECK(p_unclosed.text == "  Hello world");
        AURAGRAM_CHECK(p_unclosed.entities.size() == 2);
        auto e0 = std::dynamic_pointer_cast<auragram::api::messageEntityItalic>(p_unclosed.entities[0]);
        auto e1 = std::dynamic_pointer_cast<auragram::api::messageEntityBold>(p_unclosed.entities[1]);
        AURAGRAM_CHECK(e0 && e0->offset == 8 && e0->length == 5);
        AURAGRAM_CHECK(e1 && e1->offset == 2 && e1->length == 11);

        auto p_attr = auragram::parse_html(
            "<a data-href=\"https://evil.example\" href = \"https://ok.example\">go</a>");
        AURAGRAM_CHECK(p_attr.text == "go");
        AURAGRAM_CHECK(p_attr.entities.size() == 1);
        auto a0 = std::dynamic_pointer_cast<auragram::api::messageEntityTextUrl>(p_attr.entities[0]);
        AURAGRAM_CHECK(a0 && a0->url == "https://ok.example");

        AURAGRAM_CHECK(auragram::utf8_truncate("😀😀", 5) == "😀");
        AURAGRAM_CHECK(auragram::sanitize_pre("1 < 2\n   \t", 100) == "1 < 2");
        AURAGRAM_CHECK(("<pre>" + auragram::escape_html(auragram::sanitize_pre("1 < 2\n", 100)) + "</pre>") == "<pre>1 &lt; 2</pre>");

        auto p_long = auragram::parse_html(
            "<b>Line1</b>\n<i>Line2</i>\n<code>Line3</code>");
        auto chunks = auragram::split_parsed_text(p_long, 12);
        AURAGRAM_CHECK(chunks.size() >= 2);
        AURAGRAM_CHECK(chunks[0].text == "Line1\nLine2");
        AURAGRAM_CHECK(chunks[0].entities.size() == 2);
        auto c0_e1 = std::dynamic_pointer_cast<auragram::api::messageEntityItalic>(chunks[0].entities[1]);
        AURAGRAM_CHECK(c0_e1 && c0_e1->offset == 6 && c0_e1->length == 5);
        AURAGRAM_CHECK(chunks[1].text == "Line3");
        AURAGRAM_CHECK(chunks[1].entities.size() == 1);
        auto c1_e0 = std::dynamic_pointer_cast<auragram::api::messageEntityCode>(chunks[1].entities[0]);
        AURAGRAM_CHECK(c1_e0 && c1_e0->offset == 0 && c1_e0->length == 5);
    }

    // 7. Styled InlineButton + StateStore + Router middleware/admin/tail/persistent dedupe + EntityCache BatchGuard
    {
        auto styled = auragram::InlineButton::callback(
            "Confirm", "ok:42", auragram::ButtonStyle::Success, 5350460637182993292LL);
        AURAGRAM_CHECK(styled.style == auragram::ButtonStyle::Success);
        AURAGRAM_CHECK(styled.icon_custom_emoji_id == 5350460637182993292LL);

        auragram::bot::StateStore<int> store(std::chrono::seconds(1));
        store.set(10, 20, 1, 501);
        AURAGRAM_CHECK(store.get(10, 20) == 1);
        store.set(10, 20, 2);
        auto entry = store.get_entry({10, 20});
        AURAGRAM_CHECK(entry && entry->state == 2 && entry->anchor_msg_id == 501);
        AURAGRAM_CHECK(store.take_anchor({10, 20}) == 501);
        AURAGRAM_CHECK(!store.take_anchor({10, 20}).has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds(1100));
        AURAGRAM_CHECK(store.prune_expired() == 1 && !store.get(10, 20).has_value());

        const auto tmp_dir = std::filesystem::temp_directory_path();
        const std::string dedupe_path = (tmp_dir / "auragram_dx_dedupe_test.sqlite").string();
        const std::string cache_path = (tmp_dir / "auragram_dx_batch_test.sqlite").string();
        std::filesystem::remove(dedupe_path);
        std::filesystem::remove(cache_path);

        {
            boost::asio::io_context io;
            auragram::bot::Router r1;
            AURAGRAM_CHECK(r1.enable_persistent_dedupe(dedupe_path, 16));
            r1.require_private(true);
            r1.allow_users({1001, 1002});

            int cmd_hits = 0;
            int admin_hits = 0;
            std::string cb_tail;
            r1.command("ping", [&](const auragram::MessageEvent&, std::string_view) -> boost::asio::awaitable<void> {
                ++cmd_hits;
                co_return;
            });
            r1.admin_command("ban", {1002}, [&](const auragram::MessageEvent&, std::string_view) -> boost::asio::awaitable<void> {
                ++admin_hits;
                co_return;
            });
            r1.callback_prefix("page:", [&](const auragram::CallbackQueryEvent&, std::string_view tail) -> boost::asio::awaitable<void> {
                cb_tail = std::string(tail);
                co_return;
            });

            auragram::MessageEvent m_group;
            m_group.chat_id = 77;
            m_group.sender_id = 1001;
            m_group.msg_id = 1;
            m_group.peer_type = auragram::storage::EntityType::CHAT;
            m_group.text = "/ping";

            auragram::MessageEvent m_priv;
            m_priv.chat_id = 1001;
            m_priv.sender_id = 1001;
            m_priv.msg_id = 10;
            m_priv.peer_type = auragram::storage::EntityType::USER;
            m_priv.text = "/ping";

            auragram::MessageEvent m_admin_denied = m_priv;
            m_admin_denied.msg_id = 11;
            m_admin_denied.text = "/ban user1";

            auragram::MessageEvent m_admin_ok = m_priv;
            m_admin_ok.sender_id = 1002;
            m_admin_ok.msg_id = 12;
            m_admin_ok.text = "/ban user1";

            auragram::CallbackQueryEvent cb_page;
            cb_page.user_id = 1001;
            cb_page.peer_id = 1001;
            cb_page.data = "page:42";

            auto fg = boost::asio::co_spawn(io, r1.dispatch_message(m_group), boost::asio::use_future);
            auto fp = boost::asio::co_spawn(io, r1.dispatch_message(m_priv), boost::asio::use_future);
            auto fp_dup = boost::asio::co_spawn(io, r1.dispatch_message(m_priv), boost::asio::use_future);
            auto fa_denied = boost::asio::co_spawn(io, r1.dispatch_message(m_admin_denied), boost::asio::use_future);
            auto fa_ok = boost::asio::co_spawn(io, r1.dispatch_message(m_admin_ok), boost::asio::use_future);
            auto fc = boost::asio::co_spawn(io, r1.dispatch_callback(cb_page), boost::asio::use_future);
            io.run();

            AURAGRAM_CHECK(fg.get() == false);
            AURAGRAM_CHECK(fp.get() == true);
            AURAGRAM_CHECK(fp_dup.get() == false);
            AURAGRAM_CHECK(fa_denied.get() == true);
            AURAGRAM_CHECK(fa_ok.get() == true);
            AURAGRAM_CHECK(fc.get() == true);
            AURAGRAM_CHECK(cmd_hits == 1 && admin_hits == 1 && cb_tail == "42");
        }

        // Verify persisted dedupe survives Router reconstruction
        {
            boost::asio::io_context io;
            auragram::bot::Router r2;
            AURAGRAM_CHECK(r2.enable_persistent_dedupe(dedupe_path, 16));
            int hits = 0;
            r2.command("ping", [&](const auragram::MessageEvent&, std::string_view) -> boost::asio::awaitable<void> {
                ++hits;
                co_return;
            });
            auragram::MessageEvent m_old;
            m_old.chat_id = 1001;
            m_old.sender_id = 1001;
            m_old.msg_id = 10;
            m_old.text = "/ping";
            auto f_old = boost::asio::co_spawn(io, r2.dispatch_message(m_old), boost::asio::use_future);
            io.run();
            AURAGRAM_CHECK(f_old.get() == false && hits == 0);
        }

        // EntityCache BatchGuard
        {
            auragram::storage::EntityCache ec(cache_path);
            {
                auragram::storage::EntityCache::BatchGuard guard(ec);
                ec.cache_user(101, 9991, "alice");
                ec.cache_channel(202, 9992, "bob_group");
            }
            auto u = ec.get_entity_by_username("alice");
            auto c = ec.get_entity(202);
            AURAGRAM_CHECK(u && u->peer_id == 101 && u->access_hash == 9991);
            AURAGRAM_CHECK(c && c->type == auragram::storage::EntityType::CHANNEL && c->access_hash == 9992);
        }

        std::filesystem::remove(dedupe_path);
        std::filesystem::remove(cache_path);
    }

    std::cout << "[AuraGram DX Test] All assertions passed!\n";
    return 0;
}
