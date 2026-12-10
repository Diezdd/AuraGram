#pragma once

#include <cctype>
#include <concepts>
#include <ctime>
#include <deque>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <mutex>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <sqlite3.h>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>

#include "auragram/client.hpp"

namespace auragram::bot {

/**
 * Peer/sender metadata passed to Router middlewares without requiring a live TelegramClient.
 */
struct UpdateContext {
    TelegramClient* client = nullptr;
    const MessageEvent* message = nullptr;
    const CallbackQueryEvent* callback = nullptr;

    int64_t chat_id() const noexcept {
        if (message) return message->chat_id;
        if (callback) return callback->peer_id;
        return 0;
    }

    int64_t sender_id() const noexcept {
        if (message) return message->sender_id;
        if (callback) return callback->user_id;
        return 0;
    }

    storage::EntityType peer_type() const noexcept {
        if (message) return message->peer_type;
        if (callback) return callback->peer_type;
        return storage::EntityType::USER;
    }

    bool is_private() const noexcept {
        return peer_type() == storage::EntityType::USER;
    }
};

struct BotContext {
    TelegramClient& client;
    const MessageEvent* message = nullptr;
    const CallbackQueryEvent* callback = nullptr;

    int64_t chat_id() const noexcept {
        if (message) return message->chat_id;
        if (callback) return callback->peer_id;
        return 0;
    }

    int64_t sender_id() const noexcept {
        if (message) return message->sender_id;
        if (callback) return callback->user_id;
        return 0;
    }

    boost::asio::awaitable<SentMessage> reply_html(
        const std::string& html,
        std::optional<InlineKeyboard> kb = std::nullopt) const {
        MessageSendOptions opts;
        opts.parse_mode = ParseMode::Html;
        opts.no_webpage = true;
        opts.keyboard = std::move(kb);
        std::shared_ptr<api::IUpdates> upd;
        if (message) {
            upd = co_await client.reply(*message, html, opts);
        } else if (callback) {
            upd = co_await client.reply_to(*callback, html, opts);
        }
        co_return extract_sent_message(upd);
    }

    /**
     * Edits the current message/callback as HTML and returns explicit EditStatus
     * (Modified vs NotModified) instead of throwing on MESSAGE_NOT_MODIFIED.
     */
    boost::asio::awaitable<EditResult> try_edit_html(
        const std::string& html,
        std::optional<InlineKeyboard> kb = std::nullopt,
        bool ignore_not_modified = true) const {
        MessageSendOptions opts;
        opts.parse_mode = ParseMode::Html;
        opts.no_webpage = true;
        if (kb.has_value()) {
            opts.keyboard = std::move(kb);
        } else {
            opts.clear_markup = true;
        }
        try {
            std::shared_ptr<api::IUpdates> upd;
            if (callback) {
                upd = co_await client.edit_message(*callback, html, opts);
            } else if (message) {
                upd = co_await client.edit_message(*message, html, opts);
            }
            co_return EditResult{EditStatus::Modified, extract_sent_message(upd)};
        } catch (const RpcException& e) {
            if (ignore_not_modified &&
                e.error_message().find("MESSAGE_NOT_MODIFIED") != std::string::npos) {
                co_return EditResult{EditStatus::NotModified, {}};
            }
            throw;
        }
    }

    boost::asio::awaitable<SentMessage> edit_html(
        const std::string& html,
        std::optional<InlineKeyboard> kb = std::nullopt,
        bool ignore_not_modified = true) const {
        auto res = co_await try_edit_html(html, std::move(kb), ignore_not_modified);
        co_return res.message;
    }

    boost::asio::awaitable<SentMessage> reply_or_edit(
        const std::string& html,
        std::optional<InlineKeyboard> kb = std::nullopt,
        bool ignore_not_modified = true) const {
        if (callback) {
            co_return co_await edit_html(html, std::move(kb), ignore_not_modified);
        }
        co_return co_await reply_html(html, std::move(kb));
    }

    boost::asio::awaitable<void> answer(const std::string& text = "", bool alert = false) const {
        if (callback) {
            co_await client.answer_callback(*callback, text, alert);
        }
    }
};

class Router {
public:
    using CommandHandler = std::function<boost::asio::awaitable<void>(const MessageEvent&, std::string_view)>;
    using CommandCtxHandler = std::function<boost::asio::awaitable<void>(const BotContext&, std::string_view)>;
    using RegexHandler = std::function<boost::asio::awaitable<void>(const MessageEvent&, const std::smatch&)>;
    using MessageHandler = std::function<boost::asio::awaitable<void>(const MessageEvent&)>;
    using CallbackHandler = std::function<boost::asio::awaitable<void>(const CallbackQueryEvent&)>;
    using CallbackTailHandler = std::function<boost::asio::awaitable<void>(const CallbackQueryEvent&, std::string_view)>;
    using CallbackCtxHandler = std::function<boost::asio::awaitable<void>(const BotContext&)>;
    using CallbackPrefixCtxHandler = std::function<boost::asio::awaitable<void>(const BotContext&, std::string_view)>;
    using MessageCtxHandler = std::function<boost::asio::awaitable<void>(const BotContext&)>;
    using InlineQueryHandler = std::function<boost::asio::awaitable<void>(const InlineQueryEvent&)>;
    using Middleware = std::function<boost::asio::awaitable<bool>(const UpdateContext&)>;
    using ErrorHandler = std::function<void(const std::exception&)>;

    Router() = default;
    ~Router() { close_dedupe_db(); }
    Router(const Router&) = delete;
    Router& operator=(const Router&) = delete;

    /**
     * Enables SQLite-backed persistent message deduplication across restarts.
     */
    bool enable_persistent_dedupe(const std::string& db_path, size_t max_entries = 16384) {
        std::lock_guard<std::mutex> lk(seen_mu_);
        close_dedupe_db_locked();
        dedupe_max_entries_ = max_entries;

        if (sqlite3_open_v2(db_path.c_str(), &dedupe_db_,
                            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                            nullptr) != SQLITE_OK) {
            close_dedupe_db_locked();
            return false;
        }
        sqlite3_busy_timeout(dedupe_db_, 3000);
        const char* schema_sql =
            "PRAGMA journal_mode=WAL;"
            "PRAGMA synchronous=NORMAL;"
            "CREATE TABLE IF NOT EXISTS seen_messages ("
            "  chat_id INTEGER NOT NULL,"
            "  msg_id INTEGER NOT NULL,"
            "  seen_at INTEGER NOT NULL,"
            "  PRIMARY KEY (chat_id, msg_id)"
            ");";
        if (sqlite3_exec(dedupe_db_, schema_sql, nullptr, nullptr, nullptr) != SQLITE_OK) {
            close_dedupe_db_locked();
            return false;
        }
        if (sqlite3_prepare_v2(dedupe_db_,
                               "INSERT OR IGNORE INTO seen_messages(chat_id, msg_id, seen_at) VALUES(?, ?, ?);",
                               -1, &dedupe_insert_stmt_, nullptr) != SQLITE_OK) {
            close_dedupe_db_locked();
            return false;
        }
        if (sqlite3_prepare_v2(dedupe_db_,
                               "DELETE FROM seen_messages WHERE rowid IN ("
                               "  SELECT rowid FROM seen_messages ORDER BY seen_at ASC, rowid ASC LIMIT ?"
                               ");",
                               -1, &dedupe_trim_stmt_, nullptr) != SQLITE_OK) {
            close_dedupe_db_locked();
            return false;
        }
        return true;
    }

    /**
     * Registers a middleware invoked before command/callback dispatch.
     * Returning false aborts handling of the event.
     */
    void use(Middleware mw) {
        middlewares_.push_back(std::move(mw));
    }

    /**
     * Restricts incoming handling to private chats (optionally exempting callbacks).
     */
    void require_private(bool allow_callbacks = true) {
        use([allow_callbacks](const UpdateContext& u) -> boost::asio::awaitable<bool> {
            if (u.callback && allow_callbacks) co_return true;
            co_return u.is_private();
        });
    }

    /**
     * Restricts updates to callers whose sender/user ID is in user_ids.
     */
    void allow_users(std::vector<int64_t> user_ids) {
        auto allowed = std::make_shared<std::unordered_set<int64_t>>(user_ids.begin(), user_ids.end());
        use([allowed](const UpdateContext& u) -> boost::asio::awaitable<bool> {
            co_return allowed->contains(u.sender_id());
        });
    }

    void set_bot_username(std::string username) {
        if (!username.empty() && username[0] == '@') {
            username.erase(0, 1);
        }
        for (char& c : username) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        bot_username_ = std::move(username);
    }

    void set_prefixes(std::vector<std::string> prefixes) {
        if (!prefixes.empty()) {
            prefixes_ = std::move(prefixes);
        }
    }

    void set_only_outgoing(bool only_out) {
        only_outgoing_ = only_out;
    }

    void set_self_user_id(int64_t self_id) {
        self_user_id_ = self_id;
    }

    void set_deduplicate(bool dedup) {
        deduplicate_ = dedup;
    }

    void set_handle_edits(bool handle_edits) {
        handle_edits_ = handle_edits;
    }

    void on_error(ErrorHandler handler) {
        error_handler_ = std::move(handler);
    }

    void command(std::string cmd, CommandHandler handler) {
        normalize_cmd(cmd);
        commands_[std::move(cmd)] = std::move(handler);
    }

    void commands(std::initializer_list<std::string> cmds, const CommandHandler& handler) {
        for (const auto& c : cmds) {
            command(c, handler);
        }
    }

    void command_ctx(std::string cmd, CommandCtxHandler handler) {
        command(std::move(cmd), [this, h = std::move(handler)](const MessageEvent& ev, std::string_view args) -> boost::asio::awaitable<void> {
            if (!client_) throw std::runtime_error("Router::command_ctx requires attach(client)");
            BotContext ctx{*client_, &ev, nullptr};
            co_await h(ctx, args);
        });
    }

    void commands_ctx(std::initializer_list<std::string> cmds, const CommandCtxHandler& handler) {
        for (const auto& c : cmds) {
            command_ctx(c, handler);
        }
    }

    /**
     * Registers a command restricted to callers present in admin_ids.
     */
    void admin_command(std::string cmd, std::vector<int64_t> admin_ids, CommandHandler handler) {
        auto admins = std::make_shared<std::unordered_set<int64_t>>(admin_ids.begin(), admin_ids.end());
        command(std::move(cmd), [admins, h = std::move(handler)](const MessageEvent& ev, std::string_view args) -> boost::asio::awaitable<void> {
            if (!admins->contains(ev.sender_id)) co_return;
            co_await h(ev, args);
        });
    }

    /**
     * Registers a context command restricted to callers present in admin_ids.
     */
    void admin_command_ctx(std::string cmd, std::vector<int64_t> admin_ids, CommandCtxHandler handler) {
        auto admins = std::make_shared<std::unordered_set<int64_t>>(admin_ids.begin(), admin_ids.end());
        command_ctx(std::move(cmd), [admins, h = std::move(handler)](const BotContext& ctx, std::string_view args) -> boost::asio::awaitable<void> {
            if (!admins->contains(ctx.sender_id())) co_return;
            co_await h(ctx, args);
        });
    }

    void on_regex(const std::string& pattern, RegexHandler handler, bool outgoing_only = false) {
        regex_watchers_.push_back(RegexWatcher{
            std::regex(pattern, std::regex::icase),
            std::move(handler),
            outgoing_only
        });
    }

    void on_message(MessageHandler handler) {
        fallback_message_ = std::move(handler);
    }

    void on_message_ctx(MessageCtxHandler handler) {
        on_message([this, h = std::move(handler)](const MessageEvent& ev) -> boost::asio::awaitable<void> {
            if (!client_) throw std::runtime_error("Router::on_message_ctx requires attach(client)");
            BotContext ctx{*client_, &ev, nullptr};
            co_await h(ctx);
        });
    }

    void callback_exact(std::string data, CallbackHandler handler) {
        exact_callbacks_[std::move(data)] = std::move(handler);
    }

    void callback_exact_ctx(std::string data, CallbackCtxHandler handler) {
        callback_exact(std::move(data), [this, h = std::move(handler)](const CallbackQueryEvent& cb) -> boost::asio::awaitable<void> {
            if (!client_) throw std::runtime_error("Router::callback_exact_ctx requires attach(client)");
            BotContext ctx{*client_, nullptr, &cb};
            co_await h(ctx);
        });
    }

    template <typename Fn>
        requires std::invocable<Fn, const CallbackQueryEvent&>
    void callback_prefix(std::string prefix, Fn handler) {
        prefix_callbacks_.emplace_back(std::move(prefix), CallbackHandler(std::move(handler)));
    }

    template <typename Fn>
        requires std::invocable<Fn, const CallbackQueryEvent&, std::string_view>
    void callback_prefix(std::string prefix, Fn handler) {
        CallbackTailHandler tail_fn(std::move(handler));
        const size_t prefix_len = prefix.size();
        prefix_callbacks_.emplace_back(
            std::move(prefix),
            [tail_fn = std::move(tail_fn), prefix_len](const CallbackQueryEvent& cb) -> boost::asio::awaitable<void> {
                const std::string_view sv(cb.data);
                const std::string_view tail = (sv.size() >= prefix_len) ? sv.substr(prefix_len) : std::string_view{};
                co_await tail_fn(cb, tail);
            });
    }

    template <typename Fn>
        requires std::invocable<Fn, const BotContext&>
    void callback_prefix_ctx(std::string prefix, Fn handler) {
        CallbackCtxHandler ctx_fn(std::move(handler));
        callback_prefix(std::move(prefix), [this, h = std::move(ctx_fn)](const CallbackQueryEvent& cb) -> boost::asio::awaitable<void> {
            if (!client_) throw std::runtime_error("Router::callback_prefix_ctx requires attach(client)");
            BotContext ctx{*client_, nullptr, &cb};
            co_await h(ctx);
        });
    }

    /**
     * Registers a context prefix callback handler receiving both BotContext and the unmatched suffix tail.
     */
    template <typename Fn>
        requires std::invocable<Fn, const BotContext&, std::string_view>
    void callback_prefix_ctx(std::string prefix, Fn handler) {
        CallbackPrefixCtxHandler ctx_fn(std::move(handler));
        const size_t prefix_len = prefix.size();
        callback_prefix(std::move(prefix), [this, h = std::move(ctx_fn), prefix_len](const CallbackQueryEvent& cb) -> boost::asio::awaitable<void> {
            if (!client_) throw std::runtime_error("Router::callback_prefix_ctx requires attach(client)");
            BotContext ctx{*client_, nullptr, &cb};
            const std::string_view sv(cb.data);
            const std::string_view tail = (sv.size() >= prefix_len) ? sv.substr(prefix_len) : std::string_view{};
            co_await h(ctx, tail);
        });
    }

    void on_callback(CallbackHandler handler) {
        fallback_callback_ = std::move(handler);
    }

    void on_callback_ctx(CallbackCtxHandler handler) {
        on_callback([this, h = std::move(handler)](const CallbackQueryEvent& cb) -> boost::asio::awaitable<void> {
            if (!client_) throw std::runtime_error("Router::on_callback_ctx requires attach(client)");
            BotContext ctx{*client_, nullptr, &cb};
            co_await h(ctx);
        });
    }

    void on_inline_query(InlineQueryHandler handler) {
        inline_query_handler_ = std::move(handler);
    }

    boost::asio::awaitable<bool> dispatch_message(const MessageEvent& ev, bool is_edit = false) {
        if (client_) {
            co_await ensure_self_identity();
        }
        const bool is_allowed_out = ev.out || (self_user_id_ != 0 && ev.chat_id == self_user_id_);
        if (only_outgoing_ && !is_allowed_out) {
            co_return false;
        }
        if (deduplicate_ && !is_edit && ev.msg_id > 0 && !mark_seen(ev.chat_id, ev.msg_id)) {
            co_return false;
        }
        if (!(co_await run_middlewares(UpdateContext{client_, &ev, nullptr}))) {
            co_return false;
        }

        std::string_view sv(ev.text);
        while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\n')) {
            sv.remove_prefix(1);
        }

        for (const auto& prefix : prefixes_) {
            if (!prefix.empty() && sv.size() >= prefix.size() &&
                sv.compare(0, prefix.size(), prefix) == 0) {
                std::string_view rest = sv.substr(prefix.size());
                size_t sp = rest.find_first_of(" \t\n\r");
                std::string_view head = (sp == std::string_view::npos) ? rest : rest.substr(0, sp);
                std::string_view args;
                if (sp != std::string_view::npos) {
                    args = rest.substr(sp);
                    while (!args.empty() && (args.front() == ' ' || args.front() == '\t' || args.front() == '\r' || args.front() == '\n')) {
                        args.remove_prefix(1);
                    }
                    while (!args.empty() && (args.back() == ' ' || args.back() == '\t' || args.back() == '\r' || args.back() == '\n')) {
                        args.remove_suffix(1);
                    }
                }

                size_t at = head.find('@');
                if (at != std::string_view::npos) {
                    std::string target(head.substr(at + 1));
                    for (char& c : target) {
                        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    }
                    if (!bot_username_.empty() && target != bot_username_) {
                        co_return false;
                    }
                    head = head.substr(0, at);
                }

                std::string cmd(head);
                for (char& c : cmd) {
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                }
                auto it = commands_.find(cmd);
                if (it != commands_.end()) {
                    co_await it->second(ev, args);
                    co_return true;
                }
            }
        }

        for (const auto& rw : regex_watchers_) {
            if (rw.outgoing_only && !is_allowed_out) continue;
            std::smatch m;
            if (std::regex_search(ev.text, m, rw.re)) {
                co_await rw.handler(ev, m);
                co_return true;
            }
        }

        if (fallback_message_) {
            co_await fallback_message_(ev);
            co_return true;
        }
        co_return false;
    }

    boost::asio::awaitable<bool> dispatch_callback(const CallbackQueryEvent& cb) const {
        if (!(co_await run_middlewares(UpdateContext{client_, nullptr, &cb}))) {
            co_return false;
        }
        auto it = exact_callbacks_.find(cb.data);
        if (it != exact_callbacks_.end()) {
            co_await it->second(cb);
            co_return true;
        }
        for (const auto& [prefix, handler] : prefix_callbacks_) {
            if (cb.data.size() >= prefix.size() &&
                cb.data.compare(0, prefix.size(), prefix) == 0) {
                co_await handler(cb);
                co_return true;
            }
        }
        if (fallback_callback_) {
            co_await fallback_callback_(cb);
            co_return true;
        }
        co_return false;
    }

    void attach(TelegramClient& client) {
        client_ = &client;

        auto spawn_msg = [this, &client](const MessageEvent& ev, bool is_edit) {
            boost::asio::co_spawn(
                client.io_context(),
                [this, ev, is_edit]() -> boost::asio::awaitable<void> {
                    try {
                        co_await dispatch_message(ev, is_edit);
                    } catch (const std::exception& e) {
                        report_error(e);
                    }
                },
                boost::asio::detached);
        };

        client.on_new_message([spawn_msg](const MessageEvent& ev) { spawn_msg(ev, false); });
        if (handle_edits_) {
            client.on_edit_message([spawn_msg](const MessageEvent& ev) { spawn_msg(ev, true); });
        }

        client.on_callback_query_ex([this, &client](const CallbackQueryEvent& cb) {
            boost::asio::co_spawn(
                client.io_context(),
                [this, cb]() -> boost::asio::awaitable<void> {
                    try {
                        co_await dispatch_callback(cb);
                    } catch (const std::exception& e) {
                        report_error(e);
                    }
                },
                boost::asio::detached);
        });

        client.on_inline_query([this, &client](const InlineQueryEvent& iq) {
            if (!inline_query_handler_) return;
            boost::asio::co_spawn(
                client.io_context(),
                [this, iq]() -> boost::asio::awaitable<void> {
                    try {
                        co_await inline_query_handler_(iq);
                    } catch (const std::exception& e) {
                        report_error(e);
                    }
                },
                boost::asio::detached);
        });
    }

private:
    struct RegexWatcher {
        std::regex re;
        RegexHandler handler;
        bool outgoing_only = false;
    };

    void normalize_cmd(std::string& cmd) const {
        for (const auto& p : prefixes_) {
            if (!p.empty() && cmd.rfind(p, 0) == 0) {
                cmd.erase(0, p.size());
                break;
            }
        }
        if (!cmd.empty() && cmd[0] == '/') cmd.erase(0, 1);
        for (char& c : cmd) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }

    boost::asio::awaitable<void> ensure_self_identity() {
        const bool need_username = (!only_outgoing_ && bot_username_.empty());
        const bool need_self_id = (only_outgoing_ && self_user_id_ == 0);
        if (!need_username && !need_self_id) co_return;

        if (auto su = client_->self_user()) {
            if (self_user_id_ == 0) self_user_id_ = su->id;
            if (bot_username_.empty() && su->username.has_value() && !su->username->empty()) {
                set_bot_username(*su->username);
            }
            co_return;
        }

        if (self_fetch_attempted_) co_return;
        self_fetch_attempted_ = true;
        try {
            auto me = co_await client_->get_me();
            if (me) {
                if (self_user_id_ == 0) self_user_id_ = me->id;
                if (bot_username_.empty() && me->username.has_value() && !me->username->empty()) {
                    set_bot_username(*me->username);
                }
            }
        } catch (...) {}
    }

    bool mark_seen(int64_t chat_id, int32_t msg_id) const {
        std::lock_guard<std::mutex> lk(seen_mu_);
        if (dedupe_db_ && dedupe_insert_stmt_) {
            sqlite3_reset(dedupe_insert_stmt_);
            sqlite3_clear_bindings(dedupe_insert_stmt_);
            sqlite3_bind_int64(dedupe_insert_stmt_, 1, chat_id);
            sqlite3_bind_int(dedupe_insert_stmt_, 2, msg_id);
            sqlite3_bind_int64(dedupe_insert_stmt_, 3, static_cast<sqlite3_int64>(std::time(nullptr)));
            const int rc = sqlite3_step(dedupe_insert_stmt_);
            if (rc == SQLITE_DONE) {
                const bool is_new = sqlite3_changes(dedupe_db_) > 0;
                if (is_new && ++dedupe_writes_since_trim_ >= 256) {
                    dedupe_writes_since_trim_ = 0;
                    trim_dedupe_db_locked();
                }
                return is_new;
            }
        }
        const std::pair<int64_t, int32_t> key{chat_id, msg_id};
        if (seen_msgs_.contains(key)) return false;
        while (seen_fifo_.size() >= 4096) {
            seen_msgs_.erase(seen_fifo_.front());
            seen_fifo_.pop_front();
        }
        seen_msgs_.insert(key);
        seen_fifo_.push_back(key);
        return true;
    }

    void trim_dedupe_db_locked() const {
        if (!dedupe_db_ || !dedupe_trim_stmt_ || dedupe_max_entries_ == 0) return;
        sqlite3_stmt* count_stmt = nullptr;
        if (sqlite3_prepare_v2(dedupe_db_, "SELECT COUNT(*) FROM seen_messages;", -1, &count_stmt, nullptr) != SQLITE_OK) {
            return;
        }
        sqlite3_int64 count = 0;
        if (sqlite3_step(count_stmt) == SQLITE_ROW) {
            count = sqlite3_column_int64(count_stmt, 0);
        }
        sqlite3_finalize(count_stmt);
        if (count > static_cast<sqlite3_int64>(dedupe_max_entries_)) {
            const sqlite3_int64 excess = count - static_cast<sqlite3_int64>(dedupe_max_entries_);
            sqlite3_reset(dedupe_trim_stmt_);
            sqlite3_clear_bindings(dedupe_trim_stmt_);
            sqlite3_bind_int64(dedupe_trim_stmt_, 1, excess);
            sqlite3_step(dedupe_trim_stmt_);
        }
    }

    void close_dedupe_db() {
        std::lock_guard<std::mutex> lk(seen_mu_);
        close_dedupe_db_locked();
    }

    void close_dedupe_db_locked() {
        if (dedupe_insert_stmt_) {
            sqlite3_finalize(dedupe_insert_stmt_);
            dedupe_insert_stmt_ = nullptr;
        }
        if (dedupe_trim_stmt_) {
            sqlite3_finalize(dedupe_trim_stmt_);
            dedupe_trim_stmt_ = nullptr;
        }
        if (dedupe_db_) {
            sqlite3_close(dedupe_db_);
            dedupe_db_ = nullptr;
        }
    }

    boost::asio::awaitable<bool> run_middlewares(const UpdateContext& ctx) const {
        for (const auto& mw : middlewares_) {
            if (mw && !(co_await mw(ctx))) {
                co_return false;
            }
        }
        co_return true;
    }

    void report_error(const std::exception& e) const {
        if (error_handler_) {
            error_handler_(e);
        } else {
            std::cerr << "[auragram::bot::Router] handler error: " << e.what() << "\n";
        }
    }

    TelegramClient* client_ = nullptr;
    std::string bot_username_;
    int64_t self_user_id_ = 0;
    bool self_fetch_attempted_ = false;
    std::vector<std::string> prefixes_ = {"/"};
    bool only_outgoing_ = false;
    bool deduplicate_ = true;
    bool handle_edits_ = false;
    std::unordered_map<std::string, CommandHandler> commands_;
    std::vector<RegexWatcher> regex_watchers_;
    MessageHandler fallback_message_;
    std::unordered_map<std::string, CallbackHandler> exact_callbacks_;
    std::vector<std::pair<std::string, CallbackHandler>> prefix_callbacks_;
    CallbackHandler fallback_callback_;
    InlineQueryHandler inline_query_handler_;
    std::vector<Middleware> middlewares_;
    ErrorHandler error_handler_;
    mutable std::mutex seen_mu_;
    mutable std::set<std::pair<int64_t, int32_t>> seen_msgs_;
    mutable std::deque<std::pair<int64_t, int32_t>> seen_fifo_;
    sqlite3* dedupe_db_ = nullptr;
    sqlite3_stmt* dedupe_insert_stmt_ = nullptr;
    sqlite3_stmt* dedupe_trim_stmt_ = nullptr;
    size_t dedupe_max_entries_ = 16384;
    mutable size_t dedupe_writes_since_trim_ = 0;
};

} // namespace auragram::bot
