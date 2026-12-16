<div align="center">

<img src="assets/banner.jpg" alt="AuraGram Banner" width="100%" />

<br/><br/>

# AuraGram

**High-Performance Asynchronous C++20 Telegram MTProto 2.0 Client & Bot Library (Layer 237)**

[![C++20](https://img.shields.io/badge/C%2B%2B-20-111111?style=flat-square&logo=cplusplus&logoColor=white)](https://en.cppreference.com/w/cpp/20)
[![CI](https://github.com/Diezdd/AuraGram/actions/workflows/ci.yml/badge.svg)](https://github.com/Diezdd/AuraGram/actions/workflows/ci.yml)
[![MTProto](https://img.shields.io/badge/MTProto-2.0%20(Layer%20237)-0088cc?style=flat-square&logo=telegram&logoColor=white)](https://core.telegram.org/mtproto)
[![Platforms](https://img.shields.io/badge/Platforms-Linux%20%7C%20Windows%20%7C%20macOS%20%7C%20Android-2ea44f?style=flat-square)](#requirements--build)
[![Async](https://img.shields.io/badge/Async-Boost.Asio%20Coroutines-6f42c1?style=flat-square)](https://www.boost.org/)
[![Crypto](https://img.shields.io/badge/Crypto-OpenSSL%203.0%20EVP-d97706?style=flat-square)](https://www.openssl.org/)
[![License: MIT](https://img.shields.io/badge/License-MIT-111111?style=flat-square)](LICENSE)

**English** | **[Русский](README.ru.md)**

</div>

---

**AuraGram** is a lightweight, zero-JSON-overhead **C++20** Telegram MTProto 2.0 library built on `Boost.Asio` coroutines (`boost::asio::awaitable`), `OpenSSL 3.0` (EVP), `SQLite3`, and `zlib`.

It works seamlessly for both **User Accounts (Userbots)** and **Telegram Bots** (`@BotFather` tokens over MTProto — no 50 MB Bot API file limit), combining:
- **1,044 high-level `co_await` methods** on `TelegramClient` covering **100% of Layer 237 (`913 / 913` RPCs across all 29 namespaces)** — plus **`auragram::tl` builders** ([tl_builders.hpp](include/auragram/tl_builders.hpp)) for common input objects (`stars_amount`, `saved_gift`, `emoji_status`, `reaction`, `filter_*`, `tab_*`, `invoice_slug`, `ai_tone_*`, `call_protocol`, etc.).
- **Bot & Userbot DX Toolkit** (`auragram::bot::Router` with middlewares, admin filters & SQLite deduplication, `BotContext`, `StateStore<State>`, HTML parser/splitter, and styled inline buttons).
- **Generated typed facade `client.api()`** exposing **all 913 Layer 237 RPCs and 1,793 TL types** with automatic return type deduction.
- **Built-in session hardening**: cross-platform `AES-256-GCM` session encryption, machine fingerprint binding, stealth decryption failure, and automatic `777000` login-code shielding.

---

## Table of Contents

- [Benchmark: AuraGram vs TDLib](#benchmark-auragram-vs-tdlib)
- [Architecture](#architecture)
- [Core, Protocol & Security Features](#core-protocol--security-features)
- [Requirements & Build](#requirements--build)
- [Quick Start](#quick-start)
  - [User Account + Encrypted Session](#user-account--encrypted-session)
  - [Bot Mode & Inline Keyboards](#bot-mode--inline-keyboards)
  - [Granular Admin Rights & Permissions](#granular-admin-rights--permissions)
- [High-Level `TelegramClient` API Reference](#high-level-telegramclient-api-reference)
- [Raw Layer 237 Facade (`client.api()`) & `auragram::tl` Builders](#raw-layer-237-facade-clientapi--auragramtl-builders)
- [Testing](#testing)

---

## Benchmark: AuraGram vs TDLib

Measured side-by-side on the same machine (`4 vCPU`, `14 GiB RAM`, `Release` / `-O2`):

| Metric | AuraGram | TDLib 1.8.71 (`libtdjson`) | Comparison |
| :--- | :--- | :--- | :--- |
| **Stripped Binary / Lib Size** | **26 MB** *(full static binary)* | **37 MB** *(`libtdjson.so` alone)* | **~30% smaller** |
| **Cold Start + DB (1 client)** | **1.46 ms** | **13.66 ms** *(with caches disabled)* | **~9.3x faster** |
| **Max RSS Memory (1 client)** | **10.53 MB** | **30.90 MB** | **~2.9x less RAM** |
| **Cold Start + DB (10 clients)** | **12.02 ms** | **63.05 ms** | **~5.2x faster** |
| **Max RSS Memory (10 clients)** | **12.27 MB** *(+0.19 MB/client)* | **64.97 MB** *(+3.79 MB/client)* | **~5.3x less RAM** |

> **AuraGram Throughput (`-O2`):** TL serialize **147,087 msg/s** (`6.80 µs`), TL deserialize **512,945 msg/s** (`1.95 µs`), MTProto 2.0 `KDF+SHA256+AES-256-IGE` **78,736 pkt/s** (`12.70 µs`), full encrypted loopback E2E RPC **2,862 req/s** (`0.35 ms/req`). Run it yourself via [benchmarks/](benchmarks/).

---

## Architecture

```mermaid
flowchart LR
    App["Userbot / Bot (C++20 co_await)"] --> Client["TelegramClient (High-Level + client.api())"]
    Client --> Shield["777000 Code Shield & Event Dispatcher"]
    Client --> Session["SqliteSession (AES-256-GCM + EntityCache)"]
    Client --> Engine["MTProto 2.0 Engine (AES-IGE, Salt, PFS, SRP)"]
    Engine --> Transport["TcpTransport (Obfuscated2 + Abridged / PaddedIntermediate)"]
    Transport --> Proxy["Direct / SOCKS5 / HTTP CONNECT"]
    Proxy --> TG["Telegram DCs (Layer 237)"]
```

---

## Core, Protocol & Security Features

| Category | Capabilities |
| :--- | :--- |
| **MTProto 2.0 Engine** | Full `AuthKeyExchange` (2048-bit DH validation, Miller-Rabin + Pollard's rho PQ factorization), `server_salt` & clock-skew resync (`bad_msg_notification` 16/17), replay guard, `gzip_packed`, `msg_container` depth guard, `msgs_ack`, `keep_alive`, optional **PFS** (`bind_temp_auth_key()`). |
| **Transport & Proxies** | `Obfuscated2` (`rev_48` spec) over **Abridged** (`0xef`) or **PaddedIntermediate** (`0xdddddddd`), **SOCKS5** (auth/no-auth), **HTTP CONNECT**, strict FIFO serialized writes with UAF-safe coroutine lifetime guards. |
| **Session Encryption** | Optional `session_key` (**AES-256-GCM** + **PBKDF2-HMAC-SHA256** 100k iterations, DC-bound AAD) + cross-platform `bind_session_to_machine` (**Windows** `MachineGuid`, **Linux** `machine-id`, **Android** NDK props, **macOS** `kern.uuid`). Wrong key/machine triggers **stealth failure** (behaves identically to an expired/invalid session without leaking failure hints) + `OPENSSL_cleanse` memory zeroing. |
| **Login Code Shield** | `block_service_codes = true` (default) silently drops updates, callbacks, and message queries from Telegram's `777000` service account without logging or invoking handlers. |
| **Auth, 2FA & Sync** | User login (`start`), Bot login (`start_bot`), Sign-up (`sign_up`), QR login (`export_login_token` / `accept_login_token`), 2FA SRP (`max_2fa_attempts`), multi-DC migration (`PHONE_MIGRATE_X`, `FILE_MIGRATE_X`), `sync_updates()` with persisted `channel_pts`, `connect()`, `run_once()`, configurable backoff + jitter reconnect (`run_forever()`), and `on_connection_state`. |
| **Bot & Userbot DX** | `Router` (`command`, `command_ctx`, `admin_command`, `on_regex`, `callback_exact*`, `callback_prefix*` with unmatched tail, middlewares `use` / `require_private` / `allow_users`, SQLite `enable_persistent_dedupe`), `BotContext` (`reply_html`, `edit_html`, `try_edit_html` -> `EditResult`, `reply_or_edit`, `answer`), `StateStore<State>` FSM with TTL & anchor cleanup, and styled inline buttons (`ButtonStyle`, `icon_custom_emoji_id`). |
| **HTML & Formatting** | `parse_html` (UTF-16 surrogate pairs, `<tg-emoji>`, `<tg-spoiler>` / `<span class="tg-spoiler">`, `<blockquote expandable>`, `<br>`, HTML entity decoding, unclosed tag recovery & bounds clamping), `split_parsed_text`, `escape_html`, `utf8_truncate`, `sanitize_pre`, `fallback_plain_on_emoji_error`. |
| **Media & Files** | Chunked uploads (`upload_file`, `inputFile` + MD5 / `inputFileBig` >10 MB), unified `MediaItem` / `send_media` / `send_album` / `send_document_bytes`, and multi-DC downloads (`download_media`, `download_to_bytes`, `ProgressCallback`, 4 KB offset alignment, no 50 MB bot limit). |
| **Entity Cache** | SQLite-backed `EntityCache` with in-memory hot cache, prepared upserts, and transactional `BatchGuard` for bulk update/dialog caching. |

---

## Requirements & Build

### Dependencies
- **Compiler:** C++20 (`g++` 10+ / `clang++` 11+ / MSVC 2019+)
- **Build:** `CMake` 3.20+
- **Libraries:** `Boost` (headers / Asio 1.75+), `OpenSSL` 3.0+, `SQLite3`, `zlib`

```bash
# Debian / Ubuntu
sudo apt-get update
sudo apt-get install -y cmake g++ libboost-all-dev libssl-dev libsqlite3-dev zlib1g-dev

# Configure & Build (Release recommended; ELF GC sections enabled by default)
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
```

### CMake Options

| Option | Default | Effect |
| :--- | :--- | :--- |
| `AURAGRAM_BUILD_TESTS` | `ON` *(top-level)* / `OFF` *(subproject)* | Builds unit and mock MTProto E2E test executables. |
| `AURAGRAM_BUILD_EXAMPLES` | `OFF` | Builds standalone examples in [examples/](examples/) (`echo_bot`, `userbot`, `layer237`). |
| `AURAGRAM_BUILD_BENCHMARKS` | `OFF` | Builds the reproducible microbenchmark binary (`auragram_bench`) in [benchmarks/](benchmarks/). |
| `AURAGRAM_GC_SECTIONS` | `ON` | Enables `-ffunction-sections -fdata-sections` and `-Wl,--gc-sections` on ELF `Release`/`MinSizeRel` builds to discard unused TL constructors. |
| `AURAGRAM_SLIM_BOT` | `OFF` | Strips symbols (`-Wl,-s`) from executables linked against `auragram` in `Release`/`MinSizeRel` builds. |

<details>
<summary><b>Integrating AuraGram into Your CMake Project</b></summary>

**Option A — `CMake FetchContent` (recommended):**
```cmake
include(FetchContent)
FetchContent_Declare(
    auragram
    GIT_REPOSITORY https://github.com/Diezdd/AuraGram.git
    GIT_TAG v1.0.0
)
FetchContent_MakeAvailable(auragram)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE auragram::auragram)
```

**Option B — `add_subdirectory`:**
```cmake
add_subdirectory(/path/to/AuraGram auragram_build)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE auragram::auragram)
```

**Option C — System-wide `cmake --install`:**
```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release -DAURAGRAM_BUILD_TESTS=OFF
cmake --build build -j4
sudo cmake --install build
```

</details>

---

## Quick Start

### User Account + Encrypted Session

```cpp
#include <iostream>
#include <boost/asio.hpp>
#include "auragram/client.hpp"

using boost::asio::awaitable;

awaitable<void> run(boost::asio::io_context& io) {
    auragram::ClientConfig cfg;
    cfg.api_id = 123456;                  // Your Telegram API ID
    cfg.api_hash = "your_api_hash_here";  // Your Telegram API Hash
    cfg.session_path = "session.sqlite";

    // Security & Reliability
    cfg.session_key = "strong_local_secret";
    cfg.bind_session_to_machine = true;   // Ties session to current OS/hardware
    cfg.block_service_codes = true;       // Drops 777000 login codes silently
    cfg.auto_reconnect = true;
    cfg.max_2fa_attempts = 3;
    // cfg.use_pfs = true;
    // cfg.proxy = auragram::net::ProxyConfig::socks5("127.0.0.1", 1080);

    auragram::TelegramClient client(io, cfg);

    client.on_new_message([&](const auragram::MessageEvent& ev) {
        if (ev.text == "/ping") {
            boost::asio::co_spawn(io, client.reply_to(ev, "pong!"), boost::asio::detached);
        }
    });

    co_await client.start(
        "+15550001234",
        []() { std::string c; std::cout << "Code: "; std::cin >> c; return c; },
        []() { std::string p; std::cout << "2FA: ";  std::cin >> p; return p; }
    );

    co_await client.run_forever();
}

int main() {
    boost::asio::io_context io;
    boost::asio::co_spawn(io, run(io), boost::asio::detached);
    io.run();
}
```

### Bot Mode, Router & Inline Keyboards

```cpp
#include "auragram/bot/router.hpp"
#include "auragram/bot/state_store.hpp"

co_await client.start_bot("123456789:AAH_your_bot_token");

auragram::bot::Router router;
router.enable_persistent_dedupe("dedupe.sqlite");
router.require_private();

router.command_ctx("start", [](const auragram::bot::BotContext& ctx, std::string_view) -> awaitable<void> {
    auragram::InlineKeyboard kb = {
        {
            auragram::InlineButton::callback("Confirm", "act:ok", auragram::ButtonStyle::Primary),
            auragram::InlineButton::link("Docs", "https://core.telegram.org")
        }
    };
    co_await ctx.reply_html("<b>Hello</b> from AuraGram Bot!", std::move(kb));
});

router.callback_prefix_ctx("act:", [](const auragram::bot::BotContext& ctx, std::string_view action) -> awaitable<void> {
    co_await ctx.answer("Selected: " + std::string(action));
    co_await ctx.edit_html("<b>Action:</b> <code>" + auragram::escape_html(action) + "</code>");
});

router.attach(client);
co_await client.run_forever();
```

### Granular Admin Rights & Permissions

```cpp
// Promote admin with exact ChatAdminRights flags
auragram::ChatAdminRights rights;
rights.delete_messages = true;
rights.ban_users = true;
rights.pin_messages = true;
rights.manage_topics = true;
co_await client.promote_admin("@my_group", "@moderator", rights, "Moderator");

// Restrict a specific user with ChatPermissions
auragram::ChatPermissions perms;
perms.send_messages = true;
perms.send_media = false;
co_await client.restrict_user("@my_group", "@spammer", perms, /*until_date=*/0);

// Send message with granular options
auragram::MessageSendOptions opts;
opts.silent = true;
opts.noforwards = true;
opts.top_msg_id = 42;
co_await client.send_message_ex("@my_group", "Topic announcement", opts);
```

---

## High-Level `TelegramClient` API Reference

All methods accept `peer` as `@username`, `t.me/...` link, numeric string ID, or `int64_t peer_id` (where overloaded).

<details>
<summary><b>1. Lifecycle, Auth, Proxy & Event Handlers</b></summary>

- `connect()`, `connect_internal()`, `disconnect()`, `is_user_authorized()`, `run_once(fn)`
- `start(phone, code_cb, password_cb)`, `start_bot(bot_token)`
- `send_auth_code(phone)`, `send_sign_in(phone, code, password_cb)`, `sign_up(phone, first_name, last_name)`
- `export_login_token(except_ids)`, `accept_login_token(token)`
- `bind_temp_auth_key(expires_after_sec)`
- `sync_updates()`, `run_until_disconnected()`, `run_forever()`
- `set_proxy(proxy)`, `clear_proxy()`
- **Events:** `on_new_message`, `on_edit_message`, `on_deleted_messages`, `on_callback_query`, `on_callback_query_ex`, `on_inline_query`, `on_update`, `on_connection_state`

</details>

<details>
<summary><b>2. Messaging, Comments, Search, Pins, Drafts & Polls</b></summary>

- `send_message(peer, text, keyboard)` / `send_text(peer, text, opts)` / `send_html(peer, html, opts)` / `send_long_html(peer, html, opts, max_utf16_chars)` / `send_text_or_file(peer, html, filename, caption, opts)` / `send_message_ex(peer, text, MessageSendOptions)`
- `reply(ev, text, opts)` / `reply_sent(ev, text, opts)` / `reply_html(ev, html, opts)` / `reply_to(peer, msg_id, text, keyboard)` / `reply_to(ev, text, keyboard)` / `send_comment(channel_peer, post_msg_id, text, entities)`
- `edit_message(peer, msg_id, text, keyboard)` / `edit_message(ev, text, keyboard)` / `edit_message_ex(peer, msg_id, text, opts)` / `edit_html(peer, msg_id, html, opts, ignore_not_modified)` / `edit_reply_markup(peer, msg_id, keyboard)`
- `delete_messages(peer, msg_ids, revoke)` / `delete_message(ev, revoke)`
- `forward_messages(to_peer, from_peer, msg_ids, drop_author)` / `forward_messages_ex(...)` / `copy_message(to_peer, from_peer, msg_id, silent, noforwards, top_msg_id)`
- `pin_message(peer, msg_id, silent, pm_oneside)` / `unpin_message(peer, msg_id)` / `unpin_all_messages(peer, top_msg_id)`
- `mark_read(peer, max_id)` / `read_mentions(peer, top_msg_id)` / `read_reactions(peer, top_msg_id)`
- `send_chat_action(peer, ChatAction::Typing | UploadPhoto | RecordVideo | UploadVideo | RecordAudio | UploadAudio | UploadDocument | Cancel)`
- `send_reaction(peer, msg_id, emoticon)`
- `get_messages(peer, limit, offset_id)` / `get_message_by_id(peer, msg_id)` / `get_message_views(peer, msg_ids, increment)` / `get_replies(peer, msg_id, limit, offset_id)` / `get_discussion_message(peer, msg_id)`
- `get_saved_dialogs(limit, offset_date, exclude_pinned)` / `get_saved_history(peer, limit, offset_id)`
- `search_messages(peer, query, limit, offset_id)` / `search_global(query, limit, offset_id)`
- `send_scheduled_message(peer, text, schedule_date)` / `get_scheduled_messages(peer)` / `delete_scheduled_messages(peer, msg_ids)` / `send_scheduled_now(peer, msg_ids)`
- `save_draft(peer, text, reply_to_msg_id)` / `clear_history(peer, just_clear, revoke)`
- `translate_text(text, to_lang)` / `translate_messages(peer, msg_ids, to_lang)`
- `set_history_ttl(peer, period_seconds)` / `report_messages(peer, msg_ids, option, message)`
- `send_poll(peer, question, options, anonymous, multiple_choice, quiz, correct_option)` / `vote_poll(peer, msg_id, options)`
- `get_message_reactions(peer, msg_id, limit)` / `get_unread_mentions(peer, limit)` / `get_message_read_participants(peer, msg_id)`
- `send_location(peer, lat, lon)` / `send_contact(peer, phone, first_name, last_name)` / `send_dice(peer, emoticon)`
- `save_message(from_peer, msg_ids)` / `hide_peer_settings_bar(peer)`

</details>

<details>
<summary><b>3. Chats, Channels, Admin, Moderation & Forum Topics</b></summary>

- `get_dialogs(limit, offset_date)` / `get_pinned_dialogs(folder_id)` / `toggle_dialog_pin(peer, pinned)`
- `get_dialog_filters()` / `update_dialog_filter(id, title, include_peers)` / `delete_dialog_filter(id)` / `reorder_dialog_filters(order)`
- `archive_chat(peer)` / `unarchive_chat(peer)` / `mute_chat(peer, mute_until)` / `unmute_chat(peer)`
- `get_chat(peer)` / `get_participants(channel_peer, limit, offset)` / `search_participants(channel_peer, query, limit)` / `get_banned_users(channel_peer, query, limit)` / `get_admins(channel_peer, limit)` / `get_common_chats(user_peer, limit, max_id)`
- `create_group(title, user_peers)` / `create_channel(title, about, megagroup)` / `convert_group_to_supergroup(chat_id)` / `delete_channel(channel_peer)`
- `edit_chat_title(peer, title)` / `edit_chat_about(peer, about)` / `edit_channel_username(channel_peer, username)`
- `set_chat_permissions(peer, ChatPermissions)` / `set_chat_messages_enabled(peer, enabled)` / `restrict_user(channel_peer, user_peer, ChatPermissions, until_date)`
- `set_chat_photo(peer, file_path)` / `delete_chat_photo(peer)` / `toggle_no_forwards(peer, enabled)`
- `toggle_signatures(channel_peer, enabled, profiles)` / `toggle_pre_history_hidden(channel_peer, enabled)` / `toggle_slow_mode(channel_peer, seconds)` / `toggle_anti_spam(channel_peer, enabled)`
- `toggle_join_to_send(channel_peer, enabled)` / `toggle_join_request(channel_peer, enabled)` / `set_discussion_group(broadcast_peer, group_peer)`
- `set_channel_reactions_all(peer, allow_custom)` / `disable_channel_reactions(peer)`
- `set_channel_stickers(channel_peer, short_name)` / `get_left_channels(offset)` / `get_inactive_channels()` / `get_send_as_peers(peer)` / `get_admin_log(channel_peer, limit, query)`
- `ban_user(channel_peer, user_peer, until_date)` / `unban_user(channel_peer, user_peer)` / `kick_user(chat_peer, user_peer)` / `delete_user_history(channel_peer, user_peer)`
- `promote_admin(channel_peer, user_peer, ChatAdminRights, rank)` / `promote_admin(channel_peer, user_peer, rank)` / `demote_admin(channel_peer, user_peer)`
- `invite_to_channel(channel_peer, user_peers)`
- `join_chat(link_or_id)` / `leave_chat(link_or_id)` / `export_invite_link(peer, expire_date, usage_limit)` / `check_invite_link(link_or_hash)` / `parse_link(link)`
- `get_chat_invites(peer, revoked, limit)` / `revoke_invite_link(peer, link)` / `approve_join_request(peer, user_peer, approved)` / `get_join_requests(peer, limit)`
- `toggle_forum(channel_peer, enabled, tabs)` / `create_forum_topic(channel_peer, title, icon_color)` / `edit_forum_topic(peer, topic_id, title, closed)` / `pin_forum_topic(peer, topic_id, pinned)` / `delete_forum_topic(peer, topic_id)` / `get_forum_topics(peer, query, limit)`

</details>

<details>
<summary><b>4. Users, Contacts, Account, Privacy, Stories, Boosts & Stars</b></summary>

- `get_me()` / `get_users(peers)` / `get_full_user(peer)` / `resolve_username_async(username)` / `resolve_peer_async(peer)`
- `get_contacts()` / `get_statuses()` / `add_contact(phone, first_name, last_name)` / `delete_contacts(user_peers)` / `search_contacts(query, limit)`
- `block_user(peer)` / `unblock_user(peer)` / `get_blocked_users(limit, offset)`
- `update_profile(first_name, last_name, about)` / `update_username(username)` / `check_username(username)` / `update_birthday(day, month, year)` / `set_online(online)`
- `upload_profile_photo(file_path)` / `delete_profile_photos(photos)` / `get_user_photos(user_peer, limit, offset)` / `download_profile_photo(peer, dest_path, big)`
- `get_privacy(key)` / `set_privacy(key, rules)` / `set_global_privacy(archive_and_mute_new_noncontact_peers)` / `get_password_info()` / `get_config()`
- `update_notify_settings(peer, mute_until, silent)` / `get_notify_settings(peer)` / `reset_notify_settings()`
- `get_account_ttl()` / `set_account_ttl(days)`
- `get_peer_stories(peer)` / `send_story(peer, file_path, caption, pinned, noforwards, period)` / `delete_stories(peer, story_ids)` / `read_stories(peer, max_id)` / `send_story_reaction(peer, story_id, emoticon, add_to_recent)`
- `get_boosts_status(peer)` / `apply_boost(peer, slots)` / `get_my_boosts()`
- `get_stars_status(peer)` / `get_star_gifts()`
- `get_active_sessions()` / `reset_other_sessions()` / `logout()`

</details>

<details>
<summary><b>5. Media, Files, Stickers & Bot Management</b></summary>

- `upload_file(file_path)` / `send_file(peer, file_path, caption, keyboard, as_photo)` / `send_photo(...)` / `send_document(...)` / `send_document_bytes(peer, bytes, filename, caption, opts)` / `send_media(peer, MediaItem, opts)`
- `send_album(peer, items, opts)` / `send_voice(peer, file_path, duration, caption)` / `send_video(...)` / `send_video_note(...)` / `send_audio(...)`
- `download_media(loc | media | doc | photo | msg, dest_path, progress_cb)` / `download_to_bytes(loc | media | doc | photo | msg, progress_cb)` / `download_file(loc, dest_path)`
- `send_sticker(peer, sticker_doc)` / `get_sticker_set(short_name)` / `get_sticker_set_by_id(id, access_hash)` / `get_all_stickers()` / `get_recent_stickers(attached)` / `fave_sticker(doc, unfave)` / `save_gif(gif_doc, unsave)` / `get_saved_gifs()` / `get_custom_emoji_documents(document_ids)` / `get_custom_emoji_info(document_ids)` / `get_custom_emoji_pack(custom_emoji_id)`
- `answer_callback_query(query_id, text, alert, url, cache_time)` / `answer_inline_query(query_id, results, cache_time, is_personal, next_offset, switch_pm_text, switch_pm_parameter)`
- `get_inline_bot_results(bot_peer, chat_peer, query, offset)` / `send_inline_bot_result(peer, query_id, id)`
- `set_bot_commands(commands, scope, lang_code)` / `set_bot_commands_for_peer(peer, commands, lang_code, admins_only)` / `get_bot_commands(scope, lang_code)` / `delete_bot_commands(scope, lang_code)`
- `set_bot_menu_button(bot_peer, text, url)` / `get_bot_info(bot_peer, lang_code)` / `set_bot_info(bot_peer, lang_code, name, about, description)`

</details>

<details>
<summary><b>6. Widgets, Feed, TON Wallet, Crypto Onramp & Onchain Gifts (Layer 230–237)</b></summary>

- **Widgets & Bot Extensions:** `send_widget(...)`, `get_bot_widget_query_answer`, `set_bot_widget_query_answer`, `edit_message_widget_data`, `edit_inline_bot_message_widget_data`, `edit_widget_data`, `get_widget_public_data`, `get_profile_widget_query_answer`, `edit_profile_widget_data`, `edit_profile_widget_chat_data`, `get_profile_widget_public_data`, `add_bot_username`, `remove_bot_username`, `set_bot_settings`, `set_custom_verification`, `invite_users_to_bot`
- **Channels News, Share Themes, Transcription & AI Compose:** `edit_channel_news`, `set_share_theme`, `get_share_theme_backdrops`, `set_ai_compose_chat_style`, `transcribe_audio_file`, `get_transcription_langs`, `get_transcription_models`, `get_voip_models`, `export_no_paid_messages_token`, `import_no_paid_messages_token`, `report_not_spam`, `cancel_web_token_authorization`, `get_sim_bind_state`, `report_sim_state`
- **Channels & For You Feed:** `get_feed`, `read_feed`, `get_for_you_feed`, `get_feed_interest_categories`, `set_feed_interest_categories`, `like_feed_post`, `dislike_feed_post`, `get_feed_sponsored_messages`, `get_feed_settings`, `set_feed_selected_tab`, `set_feed_expanded_view`, `set_feed_for_you_settings`, `feed_translate_posts`, `get_feed_hidden_channels`, `set_feed_channel_hidden`
- **TON Wallet, TON Connect, Staking & Onchain StarGifts:** `get_currency_rates`, `get_onramp_providers`, `get_onramp_base_currencies`, `get_onramp_availability`, `get_onramp_limits`, `get_onramp_quote`, `create_onramp_session`, `withdraw_star_gift`, `deposit_star_gift`, `display_star_gift`, `delete_star_gift`, `withdraw_stars_revenue_to_wallet`, `buy_star_gift_onchain`, `update_star_gift_onchain_price`, `cancel_star_gift_onchain_sale`, `send_star_gift_onchain_offer`, `accept_star_gift_onchain_offer`, `decline_star_gift_onchain_offer`, `cancel_star_gift_onchain_offer`, `get_resale_star_gifts_merged`, `toncenter_request`, `toncenter_streaming_url`, `get_wallet_state`, `get_wallet_user_addresses`, `get_wallet_transactions`, `get_wallet_transactions_by_ids`, `get_wallet_transactions_by_msg_hash`, `get_wallet_existing_balance`, `get_wallet_nfts`, `wallet_send_transfer`, `get_wallet_gasless_info`, `get_wallet_staking_info`, `wallet_stake`, `wallet_unstake`, `wallet_set_card_stickers`, `export_wallet_secret_phrase`, `fetch_wallet_encrypted_secret_phrase_part`, `replace_wallet`, `disable_wallet_backup`, `get_wallet_backup_holder_dcs`, `enable_wallet_backup`, `get_wallet_proof_challenge`, `ton_connect_create_session`, `ton_connect_get_sessions`, `ton_connect_get_pending`, `ton_connect_close_session`, `ton_connect_register_key`, `ton_connect_submit_connect_result`, `ton_connect_claim_request`, `ton_connect_submit_response`, `ton_connect_next_event_id`

</details>

<details>
<summary><b>7. Communities, Chatlists, Ephemeral, AI Compose, Stats, Stories, Payments & Help (100% Namespace Coverage)</b></summary>

- **Communities & Chatlists:** `create_community`, `toggle_community_peer_link`, `get_joined_communities`, `toggle_community_collapsed_in_dialogs`, `get_community_peer_link_requests`, `toggle_community_peer_link_request_approval`, `toggle_all_community_peer_link_request_approval`, `toggle_community_participant_banned`, `get_community_participant_joined_chats`, `export_chatlist_invite`, `edit_exported_chatlist_invite`, `delete_exported_chatlist_invite`, `get_exported_chatlist_invites`, `check_chatlist_invite`, `join_chatlist_invite`, `get_chatlist_updates`, `join_chatlist_updates`, `hide_chatlist_updates`, `get_leave_chatlist_suggestions`, `leave_chatlist`
- **Ephemeral, Welcome & AI Compose Tones:** `send_ephemeral_message`, `edit_ephemeral_message`, `delete_ephemeral_message`, `report_ephemeral_message`, `get_ephemeral_callback_answer`, `delete_ephemeral_welcome_message`, `delete_all_ephemeral_welcome_messages`, `get_ephemeral_welcome_messages`, `create_ai_compose_tone`, `update_ai_compose_tone`, `save_ai_compose_tone`, `delete_ai_compose_tone`, `get_ai_compose_tone`, `get_ai_compose_tones`, `get_ai_compose_tone_example`
- **Analytics, Boosts, Stickers & Fragment:** `get_broadcast_stats`, `get_megagroup_stats`, `get_message_stats`, `get_message_public_forwards`, `get_story_stats`, `get_story_public_forwards`, `get_poll_stats`, `load_async_stats_graph`, `get_boosts_list`, `get_user_boosts`, `create_sticker_set`, `add_sticker_to_set`, `remove_sticker_from_set`, `change_sticker_position`, `set_sticker_set_thumb`, `check_sticker_short_name`, `suggest_sticker_short_name`, `change_sticker`, `rename_sticker_set`, `delete_sticker_set`, `replace_sticker`, `get_fragment_collectible_info`
- **Payments, Stars, StarGifts, Auctions & Crafting:** `get_payment_form`, `send_payment_form`, `send_stars_form`, `refund_stars_charge`, `get_stars_transactions`, `get_stars_revenue_stats`, `get_stars_revenue_withdrawal_url`, `get_stars_subscriptions`, `change_stars_subscription`, `fulfill_stars_subscription`, `check_gift_code`, `apply_gift_code`, `get_giveaway_info`, `launch_prepaid_giveaway`, `save_star_gift`, `convert_star_gift`, `upgrade_star_gift`, `transfer_star_gift`, `get_unique_star_gift`, `get_saved_star_gifts`, `update_star_gift_price`, `create_star_gift_collection`, `get_star_gift_auction_state`, `get_star_gift_active_auctions`, `send_star_gift_offer`, `resolve_star_gift_offer`, `get_craft_star_gifts`, `craft_star_gift`
- **100% Layer 237 Schema Coverage (`913 / 913` RPCs, all 29 namespaces):** `account` (135/135 — incl. Telegram Business, themes, wallpapers, ringtones, passkeys, takeout, SIM bind & browser settings), `aicompose` (8/8), `auth` (30/30), `bots` (45/45), `channels` (59/59), `chatlists` (11/11), `communities` (9/9), `contacts` (30/30), `ephemeral` (8/8), `feed` (15/15), `folders` (1/1), `fragment` (1/1), `help` (25/25), `langpack` (5/5), `messages` (274/274), `payments` (85/85), `phone` (43/43 — 1:1 VoIP, group calls, RTMP & conferences), `photos` (5/5), `premium` (5/5), `root` (11/11), `smsjobs` (7/7), `stats` (8/8), `stickers` (11/11), `stories` (33/33), `toncenter` (2/2), `updates` (3/3), `upload` (8/8), `users` (7/7), `wallet` (29/29) — totaling **1,044 high-level `awaitable` methods** on `TelegramClient`.

</details>

---

## Raw Layer 237 Facade (`client.api()`) & `auragram::tl` Builders

Every RPC from Telegram's Layer 237 schema ([api.tl](codegen/schema/api.tl)) is generated in [methods.hpp](include/auragram/api/methods.hpp) with automatic return type deduction, and [tl_builders.hpp](include/auragram/tl_builders.hpp) removes `std::make_shared` boilerplate for common input objects:

```cpp
// Concise TL type builders for high-level wrappers
co_await client.set_default_reaction(auragram::tl::reaction("🔥"));
co_await client.set_channel_main_profile_tab("@channel", auragram::tl::tab_gifts());
co_await client.update_star_gift_price(
    auragram::tl::saved_gift_slug("Rare-1"), auragram::tl::stars_amount(500));

// Direct raw RPC call when needed
auragram::api::users_getFullUser req;
req.id = std::make_shared<auragram::api::inputUserSelf>();
auto full = co_await client.api().users().getFullUser(req);
```

---

## Testing

```bash
# Built-in unit & E2E mock MTProto suites
./build/auragram_tl_test
./build/auragram_srp_test
./build/auragram_proxy_test
./build/auragram_entity_test
./build/auragram_bot_dx_test
./build/auragram_session_test
```
