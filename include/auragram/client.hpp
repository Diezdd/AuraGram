#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <boost/asio.hpp>
#include <boost/asio/awaitable.hpp>
#include <boost/asio/steady_timer.hpp>
#include <sqlite3.h>

#include "auragram/api/types.hpp"
#include "auragram/tl_builders.hpp"
#include "auragram/auth/auth_key_exchange.hpp"
#include "auragram/bot/formatting.hpp"
#include "auragram/auth/srp.hpp"
#include "auragram/crypto/crypto.hpp"
#include "auragram/media/media_input.hpp"
#include "auragram/mtproto/binary_reader.hpp"
#include "auragram/mtproto/binary_writer.hpp"
#include "auragram/mtproto/mtproto_session.hpp"
#include "auragram/mtproto/mtproto_types.hpp"
#include "auragram/net/tcp_transport.hpp"
#include "auragram/storage/entity_cache.hpp"

namespace auragram {

namespace api {
class ClientApi;
}

namespace media {
class FileManager;
}

using boost::asio::awaitable;

inline std::vector<uint8_t> gzip_decompress(const std::vector<uint8_t>& compressed_data) {
    return crypto::gzip_decompress(compressed_data);
}

enum class LogLevel {
    Debug,
    Info,
    Warn,
    Error
};

struct CustomRsaKey {
    uint64_t fingerprint = 0;
    std::vector<uint8_t> n;
    std::vector<uint8_t> e;
    bool is_old = false;
};

struct ClientConfig {
    int32_t api_id = 0;
    std::string api_hash;
    std::string session_path = "session.sqlite";
    std::string device_model = "PC";
    std::string system_version = "Linux";
    std::string app_version = "1.0";
    std::string system_lang_code = "en";
    std::string lang_pack = "";
    std::string lang_code = "en";
    int32_t layer = 237;
    int32_t initial_dc_id = 2;
    std::optional<net::ProxyConfig> proxy;
    net::TransportMode transport_mode = net::TransportMode::Abridged;
    int32_t flood_sleep_threshold = 60;
    bool auto_reconnect = true;
    int32_t max_reconnect_delay_seconds = 30;
    int32_t rpc_timeout_seconds = 30;
    int32_t max_2fa_attempts = 1;
    bool use_pfs = false;
    int64_t temp_key_lifetime_seconds = 86400;
    std::map<int, std::pair<std::string, uint16_t>> dc_overrides;
    std::vector<CustomRsaKey> extra_rsa_keys;
    std::string session_key;
    bool bind_session_to_machine = false;
    bool block_service_codes = true;
    bool sync_updates_on_start = true;
    bool drop_pending_updates = false;
    int32_t initial_reconnect_delay_seconds = 1;
    double reconnect_jitter = 0.25;
    bool quiet_reconnect_logs = false;
    std::function<void(LogLevel, const std::string&)> log_handler;
};

class SignUpRequiredException : public std::runtime_error {
public:
    explicit SignUpRequiredException(std::string terms_text = "")
        : std::runtime_error("Telegram account registration required (auth.authorizationSignUpRequired)"),
          terms_(std::move(terms_text)) {}
    const std::string& terms_of_service() const noexcept { return terms_; }

private:
    std::string terms_;
};

class RpcException : public std::runtime_error {
public:
    RpcException(int32_t error_code, std::string error_message)
        : std::runtime_error("RPC Error " + std::to_string(error_code) + ": " + error_message),
          code_(error_code),
          message_(std::move(error_message)) {}

    int32_t code() const noexcept { return code_; }
    const std::string& error_message() const noexcept { return message_; }

    std::optional<int> extract_int_suffix(const std::string& prefix) const {
        auto pos = message_.find(prefix);
        if (pos == std::string::npos) return std::nullopt;
        try {
            return std::stoi(message_.substr(pos + prefix.size()));
        } catch (...) {
            return std::nullopt;
        }
    }

    std::optional<int> flood_wait_seconds() const { return extract_int_suffix("FLOOD_WAIT_"); }
    std::optional<int> phone_migrate_dc() const { return extract_int_suffix("PHONE_MIGRATE_"); }
    std::optional<int> user_migrate_dc() const { return extract_int_suffix("USER_MIGRATE_"); }
    std::optional<int> network_migrate_dc() const { return extract_int_suffix("NETWORK_MIGRATE_"); }
    std::optional<int> file_migrate_dc() const { return extract_int_suffix("FILE_MIGRATE_"); }

    bool is_auth_error() const {
        return code_ == 401 ||
               message_.find("AUTH_KEY_UNREGISTERED") != std::string::npos ||
               message_.find("AUTH_KEY_INVALID") != std::string::npos ||
               message_.find("SESSION_REVOKED") != std::string::npos ||
               message_.find("SESSION_EXPIRED") != std::string::npos ||
               message_.find("USER_DEACTIVATED") != std::string::npos ||
               message_.find("UNAUTHORIZED") != std::string::npos;
    }

private:
    int32_t code_ = 0;
    std::string message_;
};

struct MessageEvent {
    int32_t msg_id = 0;
    int64_t chat_id = 0;
    int64_t sender_id = 0;
    storage::EntityType peer_type = storage::EntityType::USER;
    std::optional<int32_t> reply_to_msg_id = std::nullopt;
    std::string quote_text;
    std::string text;
    bool out = false;
    int32_t date = 0;
    std::shared_ptr<api::message> raw;

    bool is_private() const noexcept { return peer_type == storage::EntityType::USER; }
    bool is_group() const noexcept { return peer_type == storage::EntityType::CHAT; }
    bool is_channel() const noexcept { return peer_type == storage::EntityType::CHANNEL; }
};

struct CallbackQueryEvent {
    int64_t query_id = 0;
    int64_t user_id = 0;
    int64_t peer_id = 0;
    storage::EntityType peer_type = storage::EntityType::USER;
    int32_t msg_id = 0;
    int64_t chat_instance = 0;
    std::string data;
};

struct InlineQueryEvent {
    int64_t query_id = 0;
    int64_t user_id = 0;
    std::string query;
    std::string offset;
};

enum class ParseMode {
    None,
    Html,
};

enum class ButtonStyle {
    Default,
    Primary,
    Danger,
    Success,
};

struct InlineButton {
    std::string text;
    std::string data;
    std::string url = {};
    ButtonStyle style = ButtonStyle::Default;
    std::optional<int64_t> icon_custom_emoji_id = std::nullopt;

    static InlineButton callback(
        std::string btn_text,
        std::string cb_data,
        ButtonStyle btn_style = ButtonStyle::Default,
        std::optional<int64_t> icon_id = std::nullopt) {
        return InlineButton{
            std::move(btn_text), std::move(cb_data), {}, btn_style, icon_id};
    }

    static InlineButton link(
        std::string btn_text,
        std::string btn_url,
        ButtonStyle btn_style = ButtonStyle::Default,
        std::optional<int64_t> icon_id = std::nullopt) {
        return InlineButton{
            std::move(btn_text), {}, std::move(btn_url), btn_style, icon_id};
    }
};

enum class EditStatus {
    Modified,
    NotModified,
    Failed,
};

struct EditResult {
    EditStatus status = EditStatus::Modified;
    SentMessage message{};
};

struct CustomEmojiInfo {
    int64_t document_id = 0;
    std::string alt;
    std::optional<int64_t> stickerset_id = std::nullopt;
    std::optional<int64_t> stickerset_access_hash = std::nullopt;
    std::string stickerset_short_name;
    std::shared_ptr<api::document> document;
};

using InlineKeyboardRow = std::vector<InlineButton>;
using InlineKeyboard = std::vector<InlineKeyboardRow>;

struct InlineResultArticle {
    std::string id;
    std::string title;
    std::string description;
    std::string message_text;
    ParseMode parse_mode = ParseMode::None;
    bool no_webpage = false;
    std::optional<InlineKeyboard> keyboard = std::nullopt;
};

using ReplyInlineMarkup = api::replyInlineMarkup;
using KeyboardButtonCallback = api::inlineButtonTypeCallback;

struct PendingRpc {
    uint64_t msg_id = 0;
    std::vector<uint8_t> payload;
    std::vector<uint8_t> result;
    std::exception_ptr error;
    boost::asio::steady_timer timer;
    uint32_t attempts = 1;
    bool completed = false;

    explicit PendingRpc(boost::asio::io_context& io, std::chrono::seconds timeout = std::chrono::seconds(30))
        : timer(io, timeout) {}
};

class SqliteSession {
public:
    struct UpdatesState {
        int32_t pts = 0;
        int32_t qts = 0;
        int32_t date = 0;
        int32_t seq = 0;
    };

    int dc_id = 2;
    std::vector<uint8_t> auth_key;
    uint64_t server_salt = 0;
    int64_t time_offset = 0;

    explicit SqliteSession(const std::string& path = "session.sqlite",
                           int default_dc_id = 2,
                           std::string session_key = "",
                           bool bind_to_machine = false);
    ~SqliteSession();

    SqliteSession(const SqliteSession&) = delete;
    SqliteSession& operator=(const SqliteSession&) = delete;

    void configure_encryption(std::string session_key, bool bind_to_machine = false);

    sqlite3* get_db() const { return db_; }

    bool load();
    void save(int dc, const std::vector<uint8_t>& key, uint64_t salt, int64_t toffset = 0);
    bool import_telethon_session(const std::string& telethon_session_path);

    bool load_dc(int dc, std::vector<uint8_t>& out_key, uint64_t& out_salt, int64_t& out_toffset);
    void save_dc(int dc, const std::vector<uint8_t>& key, uint64_t salt, int64_t toffset = 0);

    bool load_updates_state(UpdatesState& out);
    void save_updates_state(const UpdatesState& st);
    std::map<int64_t, int32_t> load_channel_pts();
    void save_channel_pt(int64_t channel_id, int32_t pts);

private:
    bool encryption_enabled() const noexcept;
    void ensure_master_key();
    std::vector<uint8_t> encode_auth_key(int dc, const std::vector<uint8_t>& key);
    bool decode_auth_key(int dc, const uint8_t* ptr, int len, std::vector<uint8_t>& out);

    sqlite3* db_ = nullptr;
    std::string enc_key_material_;
    bool bind_to_machine_ = false;
    std::vector<uint8_t> master_key_;
};

struct RawQuery : public api::ITLObject {
    std::vector<uint8_t> data;
    explicit RawQuery(std::vector<uint8_t> d) : data(std::move(d)) {}
    void serialize(mtproto::BinaryWriter& writer) const override {
        writer.write_raw(data);
    }
};

enum class ChatLinkType {
    InviteHash,
    Username,
    ChatId
};

enum class ChatAction {
    Typing,
    UploadPhoto,
    RecordVideo,
    UploadVideo,
    RecordAudio,
    UploadAudio,
    UploadDocument,
    Cancel
};

struct ChatPermissions {
    bool send_messages = true;
    bool send_media = true;
    bool send_stickers = true;
    bool send_gifs = true;
    bool send_games = true;
    bool send_inline = true;
    bool embed_links = true;
    bool send_polls = true;
    bool change_info = false;
    bool invite_users = true;
    bool pin_messages = false;
    bool manage_topics = false;
    bool send_photos = true;
    bool send_videos = true;
    bool send_roundvideos = true;
    bool send_audios = true;
    bool send_voices = true;
    bool send_docs = true;
    bool send_plain = true;
};

struct ChatAdminRights {
    bool change_info = false;
    bool post_messages = false;
    bool edit_messages = false;
    bool delete_messages = false;
    bool ban_users = false;
    bool invite_users = false;
    bool pin_messages = false;
    bool add_admins = false;
    bool anonymous = false;
    bool manage_call = false;
    bool other = false;
    bool manage_topics = false;
    bool post_stories = false;
    bool edit_stories = false;
    bool delete_stories = false;
    bool manage_direct_messages = false;
    bool manage_ranks = false;
    bool manage_linked_peers = false;
    bool manage_welcome_messages = false;

    static ChatAdminRights all() {
        ChatAdminRights r;
        r.change_info = true;
        r.post_messages = true;
        r.edit_messages = true;
        r.delete_messages = true;
        r.ban_users = true;
        r.invite_users = true;
        r.pin_messages = true;
        r.add_admins = true;
        r.manage_call = true;
        r.other = true;
        r.manage_topics = true;
        r.post_stories = true;
        r.edit_stories = true;
        r.delete_stories = true;
        r.manage_direct_messages = true;
        r.manage_ranks = true;
        r.manage_linked_peers = true;
        r.manage_welcome_messages = true;
        return r;
    }
};

struct MessageSendOptions {
    std::optional<std::vector<std::shared_ptr<api::IMessageEntity>>> entities = std::nullopt;
    ParseMode parse_mode = ParseMode::None;
    std::optional<int32_t> reply_to_msg_id = std::nullopt;
    std::optional<int32_t> top_msg_id = std::nullopt;
    bool silent = false;
    bool noforwards = false;
    bool background = false;
    bool clear_draft = false;
    bool no_webpage = false;
    bool invert_media = false;
    bool clear_markup = false;
    bool fallback_plain_on_emoji_error = false;
    std::optional<int32_t> schedule_date = std::nullopt;
    std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt;
};

struct BotSettingsOptions {
    std::optional<bool> inline_mode;
    std::optional<std::string> inline_placeholder;
    std::optional<bool> inline_geo;
    std::optional<int32_t> inline_feedback;
    std::optional<bool> nochats;
    std::optional<bool> chat_history;
    std::optional<bool> business;
    std::optional<bool> can_manage_bots;
    std::optional<bool> guestchat;
    std::optional<bool> guard;
    std::optional<bool> forum_view;
    std::optional<bool> forum_can_manage_topics;
    std::optional<bool> forum_sidebar;
    std::optional<bool> bot_to_bot_communication_mode;
    std::optional<std::string> callback_mode;
};

struct ParsedChatLink {
    ChatLinkType type = ChatLinkType::Username;
    std::string value;
    int64_t chat_id = 0;
};

ParsedChatLink parse_chat_link(std::string str);

class TelegramClient {
public:
    explicit TelegramClient(boost::asio::io_context& io_context,
                            std::optional<net::ProxyConfig> proxy = std::nullopt);
    explicit TelegramClient(boost::asio::io_context& io_context, ClientConfig config);
    ~TelegramClient();

    boost::asio::io_context& io_context() noexcept { return io_context_; }
    std::shared_ptr<api::user> self_user() const noexcept { return self_user_; }

    TelegramClient(const TelegramClient&) = delete;
    TelegramClient& operator=(const TelegramClient&) = delete;

    ClientConfig& config() { return config_; }
    const ClientConfig& config() const { return config_; }

    storage::EntityCache& entity_cache() { return entity_cache_; }
    const storage::EntityCache& entity_cache() const { return entity_cache_; }

    void set_proxy(net::ProxyConfig proxy);
    void clear_proxy();
    const std::optional<net::ProxyConfig>& proxy() const { return config_.proxy; }

    std::pair<std::string, uint16_t> get_dc_endpoint(int dc_id) const;
    std::string get_dc_ip(int dc_id) const;

    awaitable<void> connect_internal();
    awaitable<void> connect() { co_await connect_internal(); }
    void disconnect();

    /// Connects, starts the receive loop, runs `fn` (callable returning awaitable<void>), and disconnects.
    template <typename Fn>
    awaitable<void> with_session(Fn&& fn) {
        co_await connect_internal();
        boost::asio::co_spawn(io_context_, run_until_disconnected(), boost::asio::detached);
        std::exception_ptr ep;
        try {
            if constexpr (std::is_invocable_v<Fn, TelegramClient&>) {
                co_await fn(*this);
            } else {
                co_await fn();
            }
        } catch (...) {
            ep = std::current_exception();
        }
        disconnect();
        if (ep) std::rethrow_exception(ep);
    }

    /// Synchronous one-shot runner for CLI tools and scripts; drives io_context and rethrows errors.
    template <typename Fn>
    void run_once(Fn&& fn) {
        std::exception_ptr ep;
        if (io_context_.stopped()) io_context_.restart();
        boost::asio::co_spawn(
            io_context_,
            [this, f = std::forward<Fn>(fn), &ep]() mutable -> awaitable<void> {
                try {
                    co_await with_session(std::move(f));
                } catch (...) {
                    ep = std::current_exception();
                }
            },
            boost::asio::detached);
        io_context_.run();
        if (ep) std::rethrow_exception(ep);
    }

    awaitable<bool> is_user_authorized();

    awaitable<void> start(std::string phone,
                          std::function<std::string()> code_callback,
                          std::function<std::string()> password_callback = {});

    awaitable<void> start_bot(const std::string& bot_token);

    std::vector<uint8_t> wrap_query(std::vector<uint8_t> query_bytes);
    std::vector<uint8_t> wrap_query_raw(std::vector<uint8_t> query_bytes, bool& initialized_flag) const;

    awaitable<void> send_auth_code(std::string phone);
    awaitable<void> send_sign_in(std::string phone, std::string code,
                                 std::function<std::string()> password_callback = {});
    awaitable<std::shared_ptr<api::auth_authorization>> sign_up(
        const std::string& phone,
        const std::string& first_name,
        const std::string& last_name = "");

    awaitable<void> run_until_disconnected();
    awaitable<void> run_forever();
    awaitable<void> sync_updates(bool dispatch_events = true);
    awaitable<void> bind_temp_auth_key(int64_t expires_after_sec = 86400);

    awaitable<std::vector<uint8_t>> invoke(std::vector<uint8_t> payload);
    awaitable<std::vector<uint8_t>> invoke_on_dc(int target_dc, std::vector<uint8_t> payload);

    awaitable<std::shared_ptr<api::ITLObject>> invoke_generic(const api::ITLObject& req);

    template <typename RespT = api::ITLObject>
    awaitable<std::shared_ptr<RespT>> invoke_tl(const api::ITLObject& req) {
        auto obj = co_await invoke_generic(req);
        auto typed = std::dynamic_pointer_cast<RespT>(obj);
        if (!typed) {
            throw std::runtime_error("TelegramClient::invoke_tl response type mismatch");
        }
        co_return typed;
    }

    // Event handlers
    void on_callback_query(std::function<void(uint64_t user_id, std::string data)> handler);
    void on_callback_query_ex(std::function<void(const CallbackQueryEvent&)> handler);
    void on_new_message(std::function<void(const MessageEvent&)> handler);
    void on_edit_message(std::function<void(const MessageEvent&)> handler);
    void on_inline_query(std::function<void(const InlineQueryEvent&)> handler);
    void on_update(std::function<void(const std::shared_ptr<api::IUpdate>&)> handler);
    void on_connection_state(std::function<void(bool connected)> handler);

    // High-level API
    awaitable<std::shared_ptr<api::user>> get_me();
    awaitable<storage::EntityInfo> resolve_username_async(const std::string& username);
    awaitable<std::shared_ptr<api::IInputPeer>> resolve_peer_async(const std::string& peer);
    std::shared_ptr<api::IInputPeer> resolve_peer(const std::string& peer);
    std::shared_ptr<api::IInputPeer> resolve_peer(int64_t peer_id);
    std::shared_ptr<api::IInputPeer> resolve_peer(int64_t peer_id, storage::EntityType peer_type);

    awaitable<std::shared_ptr<api::IUpdates>> send_message_ex(
        std::shared_ptr<api::IInputPeer> peer,
        const std::string& text,
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt,
        std::optional<std::vector<std::shared_ptr<api::IMessageEntity>>> entities = std::nullopt,
        std::optional<int32_t> reply_to_msg_id = std::nullopt,
        bool no_webpage = false);

    awaitable<void> send_message(int64_t chat_id,
                                 const std::string& text,
                                 std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt);
    awaitable<void> send_message(const std::string& peer,
                                 const std::string& text,
                                 std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt);

    awaitable<std::shared_ptr<api::IUpdates>> edit_message(
        const std::string& peer,
        int32_t msg_id,
        const std::string& text,
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> edit_message(
        int64_t peer_id,
        int32_t msg_id,
        const std::string& text,
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> edit_message_ex(
        std::shared_ptr<api::IInputPeer> peer,
        int32_t msg_id,
        const std::string& text,
        const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::IUpdates>> edit_message_ex(
        const std::string& peer,
        int32_t msg_id,
        const std::string& text,
        const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::IUpdates>> edit_message_ex(
        int64_t peer_id,
        int32_t msg_id,
        const std::string& text,
        const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::IUpdates>> edit_reply_markup(
        const std::string& peer,
        int32_t msg_id,
        std::optional<InlineKeyboard> keyboard = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> edit_reply_markup(
        int64_t peer_id,
        int32_t msg_id,
        std::optional<InlineKeyboard> keyboard = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> reply(
        const MessageEvent& ev,
        const std::string& text,
        const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::IUpdates>> reply_to(
        const MessageEvent& ev,
        const std::string& text,
        const MessageSendOptions& opts);
    awaitable<std::shared_ptr<api::IUpdates>> edit_message(
        const MessageEvent& ev,
        const std::string& text,
        const MessageSendOptions& opts);
    awaitable<std::shared_ptr<api::message>> get_reply_message(const MessageEvent& ev);
    awaitable<void> answer_callback(
        const CallbackQueryEvent& cb,
        const std::string& text = "",
        bool alert = false,
        const std::string& url = "",
        int32_t cache_time = 0);
    awaitable<std::shared_ptr<api::IUpdates>> edit_message(
        const CallbackQueryEvent& cb,
        const std::string& text,
        const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::IUpdates>> reply_to(
        const CallbackQueryEvent& cb,
        const std::string& text,
        const MessageSendOptions& opts = {});
    awaitable<SentMessage> send_text(
        const std::string& peer,
        const std::string& text,
        const MessageSendOptions& opts = {});
    awaitable<SentMessage> send_text(
        int64_t chat_id,
        const std::string& text,
        const MessageSendOptions& opts = {});
    awaitable<SentMessage> reply_sent(
        const MessageEvent& ev,
        const std::string& text,
        const MessageSendOptions& opts = {});
    awaitable<SentMessage> send_html(
        const std::string& peer,
        const std::string& html,
        const MessageSendOptions& opts = {});
    awaitable<SentMessage> send_html(
        int64_t chat_id,
        const std::string& html,
        const MessageSendOptions& opts = {});
    awaitable<SentMessage> reply_html(
        const MessageEvent& ev,
        const std::string& html,
        const MessageSendOptions& opts = {});
    awaitable<EditResult> edit_html(
        const std::string& peer,
        int32_t msg_id,
        const std::string& html,
        const MessageSendOptions& opts = {},
        bool ignore_not_modified = true);
    awaitable<EditResult> edit_html(
        int64_t chat_id,
        int32_t msg_id,
        const std::string& html,
        const MessageSendOptions& opts = {},
        bool ignore_not_modified = true);
    awaitable<std::vector<SentMessage>> send_long_html(
        const std::string& peer,
        const std::string& html,
        const MessageSendOptions& opts = {},
        int32_t max_utf16_chars = 4000);
    awaitable<std::vector<SentMessage>> send_long_html(
        int64_t chat_id,
        const std::string& html,
        const MessageSendOptions& opts = {},
        int32_t max_utf16_chars = 4000);
    awaitable<void> send_text_or_file(
        const std::string& peer,
        const std::string& html,
        const std::string& filename = "output.txt",
        const std::string& file_caption = "",
        const MessageSendOptions& opts = {},
        int32_t max_utf16_chars = 4000);
    awaitable<void> send_text_or_file(
        int64_t chat_id,
        const std::string& html,
        const std::string& filename = "output.txt",
        const std::string& file_caption = "",
        const MessageSendOptions& opts = {},
        int32_t max_utf16_chars = 4000);
    awaitable<bool> answer_inline_query(
        int64_t query_id,
        const std::vector<InlineResultArticle>& results,
        int32_t cache_time = 60,
        bool is_personal = false,
        const std::string& next_offset = "",
        const std::string& switch_pm_text = "",
        const std::string& switch_pm_parameter = "");

    awaitable<void> delete_messages(const std::string& peer,
                                    const std::vector<int32_t>& msg_ids,
                                    bool revoke = true);
    awaitable<void> delete_messages(int64_t peer_id,
                                    const std::vector<int32_t>& msg_ids,
                                    bool revoke = true);

    awaitable<void> answer_callback_query(int64_t query_id,
                                          const std::string& text = "",
                                          bool alert = false,
                                          const std::string& url = "",
                                          int32_t cache_time = 0);

    awaitable<std::vector<std::shared_ptr<api::message>>> get_messages(
        const std::string& peer,
        int32_t limit = 20,
        int32_t offset_id = 0);
    awaitable<std::vector<std::shared_ptr<api::message>>> search_messages(
        const std::string& peer,
        const std::string& query,
        int32_t limit = 20,
        int32_t offset_id = 0);
    awaitable<std::vector<std::shared_ptr<api::message>>> search_messages(
        int64_t peer_id,
        const std::string& query,
        int32_t limit = 20,
        int32_t offset_id = 0);

    awaitable<std::shared_ptr<api::IUpdates>> forward_messages(
        std::shared_ptr<api::IInputPeer> to_peer,
        std::shared_ptr<api::IInputPeer> from_peer,
        const std::vector<int32_t>& msg_ids,
        bool drop_author = false);
    awaitable<std::shared_ptr<api::IUpdates>> forward_messages(
        const std::string& to_peer,
        const std::string& from_peer,
        const std::vector<int32_t>& msg_ids,
        bool drop_author = false);
    awaitable<std::shared_ptr<api::IUpdates>> forward_messages(
        int64_t to_peer_id,
        int64_t from_peer_id,
        const std::vector<int32_t>& msg_ids,
        bool drop_author = false);

    awaitable<std::shared_ptr<api::IUpdates>> pin_message(
        const std::string& peer,
        int32_t msg_id,
        bool silent = false,
        bool pm_oneside = false);
    awaitable<std::shared_ptr<api::IUpdates>> pin_message(
        int64_t peer_id,
        int32_t msg_id,
        bool silent = false,
        bool pm_oneside = false);
    awaitable<std::shared_ptr<api::IUpdates>> unpin_message(
        const std::string& peer,
        int32_t msg_id);
    awaitable<std::shared_ptr<api::IUpdates>> unpin_message(
        int64_t peer_id,
        int32_t msg_id);

    awaitable<void> mark_read(const std::string& peer, int32_t max_id = 0);
    awaitable<void> mark_read(int64_t peer_id, int32_t max_id = 0);

    awaitable<bool> send_chat_action(const std::string& peer, ChatAction action);
    awaitable<bool> send_chat_action(int64_t peer_id, ChatAction action);

    // Chats, channels, moderation & invites
    awaitable<std::shared_ptr<api::Imessages_ChatFull>> get_chat(const std::string& peer);
    awaitable<std::shared_ptr<api::Imessages_ChatFull>> get_chat(int64_t peer_id);

    awaitable<std::vector<std::shared_ptr<api::IUser>>> get_participants(
        const std::string& channel_peer, int32_t limit = 100, int32_t offset = 0);
    awaitable<std::vector<std::shared_ptr<api::IUser>>> get_participants(
        int64_t channel_id, int32_t limit = 100, int32_t offset = 0);

    awaitable<std::shared_ptr<api::IUpdates>> create_group(
        const std::string& title, const std::vector<std::string>& user_peers);
    awaitable<std::shared_ptr<api::IUpdates>> create_channel(
        const std::string& title, const std::string& about = "", bool megagroup = false);

    awaitable<std::shared_ptr<api::IUpdates>> edit_chat_title(
        const std::string& peer, const std::string& title);
    awaitable<std::shared_ptr<api::IUpdates>> edit_chat_title(
        int64_t peer_id, const std::string& title);

    awaitable<std::shared_ptr<api::IUpdates>> ban_user(
        const std::string& channel_peer, const std::string& user_peer, int32_t until_date = 0);
    awaitable<std::shared_ptr<api::IUpdates>> ban_user(
        int64_t channel_id, int64_t user_id, int32_t until_date = 0);
    awaitable<std::shared_ptr<api::IUpdates>> unban_user(
        const std::string& channel_peer, const std::string& user_peer);
    awaitable<std::shared_ptr<api::IUpdates>> unban_user(
        int64_t channel_id, int64_t user_id);

    awaitable<std::string> export_invite_link(
        const std::string& peer,
        std::optional<int32_t> expire_date = std::nullopt,
        std::optional<int32_t> usage_limit = std::nullopt);
    awaitable<std::string> export_invite_link(
        int64_t peer_id,
        std::optional<int32_t> expire_date = std::nullopt,
        std::optional<int32_t> usage_limit = std::nullopt);

    // Users, contacts & profile
    awaitable<std::vector<std::shared_ptr<api::IUser>>> get_users(const std::vector<std::string>& peers);
    awaitable<std::shared_ptr<api::Iusers_UserFull>> get_full_user(const std::string& peer);
    awaitable<std::shared_ptr<api::Iusers_UserFull>> get_full_user(int64_t user_id);
    awaitable<std::vector<std::shared_ptr<api::IUser>>> get_contacts();
    awaitable<bool> block_user(const std::string& peer);
    awaitable<bool> block_user(int64_t user_id);
    awaitable<bool> unblock_user(const std::string& peer);
    awaitable<bool> unblock_user(int64_t user_id);
    awaitable<std::shared_ptr<api::IUser>> update_profile(
        std::optional<std::string> first_name = std::nullopt,
        std::optional<std::string> last_name = std::nullopt,
        std::optional<std::string> about = std::nullopt);

    // Albums, voice notes & profile photos
    awaitable<std::shared_ptr<api::IUpdates>> send_album(
        const std::string& peer,
        const std::vector<std::string>& file_paths,
        const std::string& caption = "");
    awaitable<std::shared_ptr<api::IUpdates>> send_album(
        int64_t peer_id,
        const std::vector<std::string>& file_paths,
        const std::string& caption = "");
    awaitable<void> send_voice(
        const std::string& peer,
        const std::string& file_path,
        int32_t duration = 0,
        const std::string& caption = "");
    awaitable<void> send_voice(
        int64_t peer_id,
        const std::string& file_path,
        int32_t duration = 0,
        const std::string& caption = "");
    awaitable<bool> download_profile_photo(
        const std::string& peer,
        const std::string& dest_path,
        bool big = true);
    awaitable<bool> download_profile_photo(
        int64_t peer_id,
        const std::string& dest_path,
        bool big = true);

    // Events: deleted messages
    void on_deleted_messages(std::function<void(const std::vector<int32_t>& msg_ids, int64_t channel_id)> handler);

    // Admin, channel & forum management
    awaitable<std::shared_ptr<api::IUpdates>> promote_admin(
        const std::string& channel_peer,
        const std::string& user_peer,
        const std::string& rank = "");
    awaitable<std::shared_ptr<api::IUpdates>> promote_admin(
        int64_t channel_id,
        int64_t user_id,
        const std::string& rank = "");
    awaitable<std::shared_ptr<api::IUpdates>> promote_admin(
        const std::string& channel_peer,
        const std::string& user_peer,
        const ChatAdminRights& rights,
        const std::string& rank = "");
    awaitable<std::shared_ptr<api::IUpdates>> promote_admin(
        int64_t channel_id,
        int64_t user_id,
        const ChatAdminRights& rights,
        const std::string& rank = "");
    awaitable<std::shared_ptr<api::IUpdates>> demote_admin(
        const std::string& channel_peer,
        const std::string& user_peer);
    awaitable<std::shared_ptr<api::IUpdates>> demote_admin(
        int64_t channel_id,
        int64_t user_id);
    awaitable<std::vector<std::shared_ptr<api::IUser>>> get_admins(
        const std::string& channel_peer,
        int32_t limit = 100);
    awaitable<std::vector<std::shared_ptr<api::IUser>>> get_admins(
        int64_t channel_id,
        int32_t limit = 100);
    awaitable<bool> edit_chat_about(const std::string& peer, const std::string& about);
    awaitable<bool> edit_chat_about(int64_t peer_id, const std::string& about);
    awaitable<void> kick_user(const std::string& chat_peer, const std::string& user_peer);
    awaitable<void> kick_user(int64_t chat_id, int64_t user_id);
    awaitable<std::shared_ptr<api::IUpdates>> invite_to_channel(
        const std::string& channel_peer,
        const std::vector<std::string>& user_peers);
    awaitable<std::shared_ptr<api::IUpdates>> create_forum_topic(
        const std::string& channel_peer,
        const std::string& title,
        std::optional<int32_t> icon_color = std::nullopt);

    // Polls, replies & message lookup
    awaitable<std::shared_ptr<api::IUpdates>> send_poll(
        const std::string& peer,
        const std::string& question,
        const std::vector<std::string>& options,
        bool anonymous = true,
        bool multiple_choice = false,
        bool quiz = false,
        std::optional<int32_t> correct_option = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> send_poll(
        int64_t peer_id,
        const std::string& question,
        const std::vector<std::string>& options,
        bool anonymous = true,
        bool multiple_choice = false,
        bool quiz = false,
        std::optional<int32_t> correct_option = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> vote_poll(
        const std::string& peer,
        int32_t msg_id,
        const std::vector<std::vector<uint8_t>>& options);
    awaitable<std::shared_ptr<api::message>> get_message_by_id(
        const std::string& peer,
        int32_t msg_id);
    awaitable<std::shared_ptr<api::message>> get_message_by_id(
        int64_t peer_id,
        int32_t msg_id);
    awaitable<std::shared_ptr<api::IUpdates>> reply_to(
        const std::string& peer,
        int32_t reply_to_msg_id,
        const std::string& text,
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> reply_to(
        int64_t peer_id,
        int32_t reply_to_msg_id,
        const std::string& text,
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt);

    // Contacts, status & archive folders
    awaitable<std::vector<std::shared_ptr<api::IUser>>> add_contact(
        const std::string& phone,
        const std::string& first_name,
        const std::string& last_name = "");
    awaitable<bool> delete_contacts(const std::vector<std::string>& user_peers);
    awaitable<bool> set_online(bool online = true);
    awaitable<std::shared_ptr<api::IUpdates>> archive_chat(const std::string& peer);
    awaitable<std::shared_ptr<api::IUpdates>> archive_chat(int64_t peer_id);
    awaitable<std::shared_ptr<api::IUpdates>> unarchive_chat(const std::string& peer);
    awaitable<std::shared_ptr<api::IUpdates>> unarchive_chat(int64_t peer_id);

    // Stickers & GIFs
    awaitable<std::shared_ptr<api::IUpdates>> send_sticker(
        const std::string& peer, const std::shared_ptr<api::IDocument>& sticker_doc);
    awaitable<std::shared_ptr<api::IUpdates>> send_sticker(
        int64_t peer_id, const std::shared_ptr<api::IDocument>& sticker_doc);
    awaitable<std::shared_ptr<api::Imessages_StickerSet>> get_sticker_set(
        const std::string& short_name);
    awaitable<std::shared_ptr<api::Imessages_StickerSet>> get_sticker_set_by_id(
        int64_t id, int64_t access_hash);
    awaitable<std::vector<CustomEmojiInfo>> get_custom_emoji_info(
        const std::vector<int64_t>& document_ids);
    awaitable<std::shared_ptr<api::Imessages_StickerSet>> get_custom_emoji_pack(
        int64_t custom_emoji_id);
    awaitable<bool> save_gif(
        const std::shared_ptr<api::IDocument>& gif_doc, bool unsave = false);

    // Scheduled messages, drafts & history cleanup
    awaitable<std::shared_ptr<api::IUpdates>> send_scheduled_message(
        const std::string& peer, const std::string& text, int32_t schedule_date);
    awaitable<std::shared_ptr<api::IUpdates>> send_scheduled_message(
        int64_t peer_id, const std::string& text, int32_t schedule_date);
    awaitable<std::vector<std::shared_ptr<api::message>>> get_scheduled_messages(
        const std::string& peer);
    awaitable<std::vector<std::shared_ptr<api::message>>> get_scheduled_messages(
        int64_t peer_id);
    awaitable<bool> save_draft(
        const std::string& peer,
        const std::string& text,
        std::optional<int32_t> reply_to_msg_id = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> clear_history(
        const std::string& peer, bool just_clear = false, bool revoke = true);
    awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> clear_history(
        int64_t peer_id, bool just_clear = false, bool revoke = true);

    // Invites, admin log, slow mode & username
    awaitable<std::shared_ptr<api::IChatInvite>> check_invite_link(const std::string& link_or_hash);
    awaitable<std::shared_ptr<api::Ichannels_AdminLogResults>> get_admin_log(
        const std::string& channel_peer, int32_t limit = 50, const std::string& query = "");
    awaitable<std::shared_ptr<api::IUpdates>> toggle_slow_mode(
        const std::string& channel_peer, int32_t seconds);
    awaitable<bool> edit_channel_username(
        const std::string& channel_peer, const std::string& username);

    // Stories, sessions & logout
    awaitable<std::shared_ptr<api::Istories_PeerStories>> get_peer_stories(const std::string& peer);
    awaitable<std::shared_ptr<api::Iaccount_Authorizations>> get_active_sessions();
    awaitable<bool> reset_other_sessions();
    awaitable<std::shared_ptr<api::Iauth_LoggedOut>> logout();

    // Inline bots & bot commands
    awaitable<std::shared_ptr<api::Imessages_BotResults>> get_inline_bot_results(
        const std::string& bot_peer,
        const std::string& chat_peer,
        const std::string& query,
        const std::string& offset = "");
    awaitable<std::shared_ptr<api::IUpdates>> send_inline_bot_result(
        const std::string& peer, int64_t query_id, const std::string& id);
    awaitable<bool> set_bot_commands(
        const std::vector<std::pair<std::string, std::string>>& commands,
        std::shared_ptr<api::IBotCommandScope> scope = nullptr,
        const std::string& lang_code = "");
    awaitable<bool> set_bot_commands_for_peer(
        const std::string& peer,
        const std::vector<std::pair<std::string, std::string>>& commands,
        const std::string& lang_code = "",
        bool admins_only = false);
    awaitable<bool> set_bot_commands_for_peer(
        int64_t chat_id,
        const std::vector<std::pair<std::string, std::string>>& commands,
        const std::string& lang_code = "",
        bool admins_only = false);

    // MessageEvent convenience shortcuts
    awaitable<std::shared_ptr<api::IUpdates>> reply_to(
        const MessageEvent& ev,
        const std::string& text,
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> edit_message(
        const MessageEvent& ev,
        const std::string& text,
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt);
    awaitable<void> delete_message(const MessageEvent& ev, bool revoke = true);

    // Account, privacy, notifications, TTL & QR login
    awaitable<std::shared_ptr<api::IUser>> update_username(const std::string& username);
    awaitable<bool> check_username(const std::string& username);
    awaitable<std::shared_ptr<api::Iaccount_PrivacyRules>> get_privacy(
        std::shared_ptr<api::IInputPrivacyKey> key);
    awaitable<std::shared_ptr<api::Iaccount_PrivacyRules>> set_privacy(
        std::shared_ptr<api::IInputPrivacyKey> key,
        std::vector<std::shared_ptr<api::IInputPrivacyRule>> rules);
    awaitable<bool> update_notify_settings(
        const std::string& peer,
        std::optional<int32_t> mute_until = std::nullopt,
        std::optional<bool> silent = std::nullopt);
    awaitable<bool> mute_chat(const std::string& peer, int32_t mute_until = 2147483647);
    awaitable<bool> unmute_chat(const std::string& peer);
    awaitable<std::shared_ptr<api::IPeerNotifySettings>> get_notify_settings(const std::string& peer);
    awaitable<bool> reset_notify_settings();
    awaitable<int32_t> get_account_ttl();
    awaitable<bool> set_account_ttl(int32_t days);
    awaitable<std::shared_ptr<api::Iauth_LoginToken>> export_login_token(
        const std::vector<int64_t>& except_ids = {});
    awaitable<std::shared_ptr<api::IAuthorization>> accept_login_token(
        const std::vector<uint8_t>& token);

    // Profile photos
    awaitable<std::shared_ptr<api::Iphotos_Photo>> upload_profile_photo(const std::string& file_path);
    awaitable<std::vector<int64_t>> delete_profile_photos(
        const std::vector<std::shared_ptr<api::IInputPhoto>>& photos);
    awaitable<std::shared_ptr<api::Iphotos_Photos>> get_user_photos(
        const std::string& user_peer, int32_t limit = 20, int32_t offset = 0);

    // Extended messages: global search, threads, mentions, pinned dialogs, translate, TTL, topics, report
    awaitable<std::vector<std::shared_ptr<api::message>>> search_global(
        const std::string& query, int32_t limit = 20, int32_t offset_id = 0);
    awaitable<std::vector<std::shared_ptr<api::message>>> get_replies(
        const std::string& peer, int32_t msg_id, int32_t limit = 20, int32_t offset_id = 0);
    awaitable<std::shared_ptr<api::Imessages_DiscussionMessage>> get_discussion_message(
        const std::string& peer, int32_t msg_id);
    awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> read_mentions(
        const std::string& peer, std::optional<int32_t> top_msg_id = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> read_reactions(
        const std::string& peer, std::optional<int32_t> top_msg_id = std::nullopt);
    awaitable<bool> toggle_dialog_pin(const std::string& peer, bool pinned = true);
    awaitable<std::shared_ptr<api::Imessages_PeerDialogs>> get_pinned_dialogs(int32_t folder_id = 0);
    awaitable<std::string> translate_text(const std::string& text, const std::string& to_lang);
    awaitable<std::shared_ptr<api::Imessages_TranslatedText>> translate_messages(
        const std::string& peer, const std::vector<int32_t>& msg_ids, const std::string& to_lang);
    awaitable<std::shared_ptr<api::IUpdates>> set_history_ttl(
        const std::string& peer, int32_t period_seconds);
    awaitable<std::shared_ptr<api::IUpdates>> edit_forum_topic(
        const std::string& peer,
        int32_t topic_id,
        std::optional<std::string> title = std::nullopt,
        std::optional<bool> closed = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_ForumTopics>> get_forum_topics(
        const std::string& peer,
        const std::string& query = "",
        int32_t limit = 50,
        std::optional<int64_t> icon_emoji_id = std::nullopt,
        std::optional<bool> closed = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> unpin_all_messages(
        const std::string& peer, std::optional<int32_t> top_msg_id = std::nullopt);
    awaitable<std::shared_ptr<api::IReportResult>> report_messages(
        const std::string& peer,
        const std::vector<int32_t>& msg_ids,
        const std::vector<uint8_t>& option = {},
        const std::string& message = "");

    // Channels & contacts extended
    awaitable<std::shared_ptr<api::IUpdates>> delete_channel(const std::string& channel_peer);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_signatures(
        const std::string& channel_peer, bool enabled, bool profiles = false);
    awaitable<bool> set_channel_stickers(
        const std::string& channel_peer, const std::string& short_name);
    awaitable<std::shared_ptr<api::Imessages_Chats>> get_left_channels(int32_t offset = 0);
    awaitable<std::shared_ptr<api::Ichannels_SendAsPeers>> get_send_as_peers(const std::string& peer);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_pre_history_hidden(
        const std::string& channel_peer, bool enabled);
    awaitable<std::shared_ptr<api::Icontacts_Found>> search_contacts(
        const std::string& query, int32_t limit = 20);
    awaitable<std::shared_ptr<api::Icontacts_Blocked>> get_blocked_users(
        int32_t limit = 50, int32_t offset = 0);

    // Chat permissions, photos, protection, join requests & invite management
    awaitable<std::shared_ptr<api::IUpdates>> set_chat_permissions(
        const std::string& peer, const ChatPermissions& perms);
    awaitable<std::shared_ptr<api::IUpdates>> set_chat_permissions(
        int64_t peer_id, const ChatPermissions& perms);
    awaitable<std::shared_ptr<api::IUpdates>> set_chat_messages_enabled(
        const std::string& peer, bool enabled);
    awaitable<std::shared_ptr<api::IUpdates>> set_chat_messages_enabled(
        int64_t peer_id, bool enabled);
    awaitable<std::shared_ptr<api::IUpdates>> set_chat_photo(
        const std::string& peer, const std::string& file_path);
    awaitable<std::shared_ptr<api::IUpdates>> delete_chat_photo(const std::string& peer);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_no_forwards(
        const std::string& peer, bool enabled);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_join_to_send(
        const std::string& channel_peer, bool enabled);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_join_request(
        const std::string& channel_peer, bool enabled);
    awaitable<std::shared_ptr<api::Imessages_ExportedChatInvites>> get_chat_invites(
        const std::string& peer, bool revoked = false, int32_t limit = 50);
    awaitable<std::shared_ptr<api::Imessages_ExportedChatInvite>> revoke_invite_link(
        const std::string& peer, const std::string& link);
    awaitable<std::shared_ptr<api::IUpdates>> approve_join_request(
        const std::string& peer, const std::string& user_peer, bool approved = true);
    awaitable<std::shared_ptr<api::Imessages_ChatInviteImporters>> get_join_requests(
        const std::string& peer, int32_t limit = 50);
    awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> delete_user_history(
        const std::string& channel_peer, const std::string& user_peer);

    // Media & message extras
    awaitable<void> send_photo(
        const std::string& peer,
        const std::string& file_path,
        const std::string& caption = "",
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt);
    awaitable<void> send_document(
        const std::string& peer,
        const std::string& file_path,
        const std::string& caption = "",
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt);
    awaitable<void> send_document_bytes(
        const std::string& peer,
        std::span<const uint8_t> bytes,
        const std::string& filename,
        const std::string& caption = "",
        const MessageSendOptions& opts = {});
    awaitable<void> send_document_bytes(
        int64_t peer_id,
        std::span<const uint8_t> bytes,
        const std::string& filename,
        const std::string& caption = "",
        const MessageSendOptions& opts = {});

    // Unified media API (file or memory, any media type, single or album)
    awaitable<std::shared_ptr<api::IUpdates>> send_media(
        const std::string& peer,
        const MediaItem& item,
        const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::IUpdates>> send_media(
        int64_t peer_id,
        const MediaItem& item,
        const MessageSendOptions& opts = {});
    awaitable<std::vector<std::shared_ptr<api::IUpdates>>> send_album(
        const std::string& peer,
        const std::vector<MediaItem>& items,
        const MessageSendOptions& opts = {});
    awaitable<std::vector<std::shared_ptr<api::IUpdates>>> send_album(
        int64_t peer_id,
        const std::vector<MediaItem>& items,
        const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::IUpdates>> send_location(
        const std::string& peer, double lat, double lon);
    awaitable<std::shared_ptr<api::IUpdates>> send_contact(
        const std::string& peer,
        const std::string& phone,
        const std::string& first_name,
        const std::string& last_name = "");
    awaitable<std::shared_ptr<api::Imessages_MessageReactionsList>> get_message_reactions(
        const std::string& peer, int32_t msg_id, int32_t limit = 50);
    awaitable<std::vector<std::shared_ptr<api::message>>> get_unread_mentions(
        const std::string& peer, int32_t limit = 20);
    awaitable<std::shared_ptr<api::IUpdates>> delete_scheduled_messages(
        const std::string& peer, const std::vector<int32_t>& msg_ids);
    awaitable<std::shared_ptr<api::IUpdates>> send_scheduled_now(
        const std::string& peer, const std::vector<int32_t>& msg_ids);

    // Account & bot extras
    awaitable<std::shared_ptr<api::Iaccount_Password>> get_password_info();
    awaitable<std::shared_ptr<api::IGlobalPrivacySettings>> set_global_privacy(
        bool archive_and_mute_new_noncontact_peers);
    awaitable<std::vector<std::shared_ptr<api::IBotCommand>>> get_bot_commands(
        std::shared_ptr<api::IBotCommandScope> scope = nullptr,
        const std::string& lang_code = "");
    awaitable<bool> delete_bot_commands(
        std::shared_ptr<api::IBotCommandScope> scope = nullptr,
        const std::string& lang_code = "");

    // Forums, channels, reactions, anti-spam & boosts
    awaitable<std::shared_ptr<api::IUpdates>> toggle_forum(
        const std::string& channel_peer,
        bool enabled,
        bool tabs = false,
        bool sidebar = false);
    awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> delete_forum_topic(
        const std::string& peer, int32_t topic_id);
    awaitable<std::shared_ptr<api::IUpdates>> pin_forum_topic(
        const std::string& peer, int32_t topic_id, bool pinned);
    awaitable<bool> set_discussion_group(
        const std::string& broadcast_peer, const std::string& group_peer);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_anti_spam(
        const std::string& channel_peer, bool enabled);
    awaitable<std::shared_ptr<api::IUpdates>> set_channel_reactions_all(
        const std::string& peer, bool allow_custom = true);
    awaitable<std::shared_ptr<api::IUpdates>> disable_channel_reactions(
        const std::string& peer);
    awaitable<std::shared_ptr<api::Imessages_InactiveChats>> get_inactive_channels();
    awaitable<std::shared_ptr<api::Ipremium_BoostsStatus>> get_boosts_status(const std::string& peer);
    awaitable<std::shared_ptr<api::Ipremium_MyBoosts>> apply_boost(
        const std::string& peer, const std::vector<int32_t>& slots = {});
    awaitable<std::shared_ptr<api::Ipremium_MyBoosts>> get_my_boosts();
    awaitable<std::shared_ptr<api::Ipayments_StarsStatus>> get_stars_status(
        const std::string& peer = "me");
    awaitable<std::shared_ptr<api::Ipayments_StarGifts>> get_star_gifts();

    // Rich media: video, video_note, audio, dice, read receipts, save, folders, stickers, config
    awaitable<void> send_video(
        const std::string& peer,
        const std::string& file_path,
        double duration = 0.0,
        int32_t width = 0,
        int32_t height = 0,
        const std::string& caption = "");
    awaitable<void> send_video_note(
        const std::string& peer,
        const std::string& file_path,
        double duration = 0.0,
        int32_t length = 240);
    awaitable<void> send_audio(
        const std::string& peer,
        const std::string& file_path,
        int32_t duration = 0,
        const std::string& title = "",
        const std::string& performer = "",
        const std::string& caption = "");
    awaitable<std::shared_ptr<api::IUpdates>> send_dice(
        const std::string& peer, const std::string& emoticon = "\xF0\x9F\x8E\xB2");
    awaitable<std::vector<std::shared_ptr<api::IReadParticipantDate>>> get_message_read_participants(
        const std::string& peer, int32_t msg_id);
    awaitable<std::shared_ptr<api::IUpdates>> save_message(
        const std::string& from_peer, const std::vector<int32_t>& msg_ids);
    awaitable<bool> hide_peer_settings_bar(const std::string& peer);
    awaitable<bool> update_birthday(
        std::optional<int32_t> day,
        std::optional<int32_t> month,
        std::optional<int32_t> year = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_SavedGifs>> get_saved_gifs();
    awaitable<std::shared_ptr<api::Imessages_AllStickers>> get_all_stickers();
    awaitable<std::shared_ptr<api::Imessages_RecentStickers>> get_recent_stickers(bool attached = false);
    awaitable<bool> fave_sticker(const std::shared_ptr<api::IDocument>& doc, bool unfave = false);
    awaitable<std::shared_ptr<api::Imessages_DialogFilters>> get_dialog_filters();
    awaitable<bool> update_dialog_filter(
        int32_t id, const std::string& title, const std::vector<std::string>& include_peers);
    awaitable<bool> delete_dialog_filter(int32_t id);
    awaitable<std::shared_ptr<api::IConfig>> get_config();

    // Granular messaging, moderation, stories, saved dialogs & bots
    awaitable<std::shared_ptr<api::IUpdates>> restrict_user(
        const std::string& channel_peer,
        const std::string& user_peer,
        const ChatPermissions& perms,
        int32_t until_date = 0);
    awaitable<std::shared_ptr<api::IUpdates>> restrict_user(
        int64_t channel_id,
        int64_t user_id,
        const ChatPermissions& perms,
        int32_t until_date = 0);
    awaitable<std::shared_ptr<api::IUpdates>> send_message_ex(
        std::shared_ptr<api::IInputPeer> peer,
        const std::string& text,
        const MessageSendOptions& opts);
    awaitable<std::shared_ptr<api::IUpdates>> send_message_ex(
        const std::string& peer,
        const std::string& text,
        const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::IUpdates>> send_message_ex(
        int64_t chat_id,
        const std::string& text,
        const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::IUpdates>> forward_messages_ex(
        const std::string& to_peer,
        const std::string& from_peer,
        const std::vector<int32_t>& msg_ids,
        bool drop_author = false,
        bool drop_media_captions = false,
        bool silent = false,
        bool noforwards = false,
        std::optional<int32_t> top_msg_id = std::nullopt,
        std::optional<int32_t> schedule_date = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> copy_message(
        const std::string& to_peer,
        const std::string& from_peer,
        int32_t msg_id,
        bool silent = false,
        bool noforwards = false,
        std::optional<int32_t> top_msg_id = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> send_comment(
        const std::string& channel_peer,
        int32_t post_msg_id,
        const std::string& text,
        std::optional<std::vector<std::shared_ptr<api::IMessageEntity>>> entities = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_MessageViews>> get_message_views(
        const std::string& peer,
        const std::vector<int32_t>& msg_ids,
        bool increment = true);
    awaitable<std::vector<std::shared_ptr<api::IUser>>> get_banned_users(
        const std::string& channel_peer,
        const std::string& query = "",
        int32_t limit = 100);
    awaitable<std::vector<std::shared_ptr<api::IUser>>> search_participants(
        const std::string& channel_peer,
        const std::string& query,
        int32_t limit = 100);
    awaitable<std::shared_ptr<api::IUpdates>> convert_group_to_supergroup(int64_t chat_id);
    awaitable<std::shared_ptr<api::Imessages_Chats>> get_common_chats(
        const std::string& user_peer,
        int32_t limit = 100,
        int64_t max_id = 0);
    awaitable<std::vector<std::shared_ptr<api::IContactStatus>>> get_statuses();
    awaitable<std::shared_ptr<api::IUpdates>> send_story(
        const std::string& peer,
        const std::string& file_path,
        const std::string& caption = "",
        bool pinned = false,
        bool noforwards = false,
        std::optional<int32_t> period = std::nullopt);
    awaitable<std::vector<int32_t>> delete_stories(
        const std::string& peer,
        const std::vector<int32_t>& story_ids);
    awaitable<std::vector<int32_t>> read_stories(
        const std::string& peer,
        int32_t max_id);
    awaitable<std::shared_ptr<api::IUpdates>> send_story_reaction(
        const std::string& peer,
        int32_t story_id,
        const std::string& emoticon,
        bool add_to_recent = true);
    awaitable<std::vector<std::shared_ptr<api::IDocument>>> get_custom_emoji_documents(
        const std::vector<int64_t>& document_ids);
    awaitable<std::shared_ptr<api::Imessages_SavedDialogs>> get_saved_dialogs(
        int32_t limit = 50,
        int32_t offset_date = 0,
        bool exclude_pinned = false);
    awaitable<std::shared_ptr<api::Imessages_Messages>> get_saved_history(
        const std::string& peer,
        int32_t limit = 50,
        int32_t offset_id = 0);
    awaitable<bool> reorder_dialog_filters(const std::vector<int32_t>& order);
    awaitable<bool> set_bot_menu_button(
        const std::string& bot_peer,
        const std::string& text = "",
        const std::string& url = "");
    awaitable<std::shared_ptr<api::Ibots_BotInfo>> get_bot_info(
        const std::string& bot_peer = "",
        const std::string& lang_code = "");
    awaitable<bool> set_bot_info(
        const std::string& bot_peer = "",
        const std::string& lang_code = "",
        const std::string& name = "",
        const std::string& about = "",
        const std::string& description = "");

    awaitable<std::shared_ptr<api::Imessages_Dialogs>> get_dialogs(
        int32_t limit = 20,
        int32_t offset_date = 0);

    awaitable<void> send_reaction(std::string peer, int msg_id, std::string emoticon);
    awaitable<void> send_reaction(int64_t peer_id, int msg_id, std::string emoticon);

    static ParsedChatLink parse_link(const std::string& link) { return parse_chat_link(link); }
    awaitable<void> join_chat(std::string link);
    awaitable<void> join_chat(int64_t chat_id);
    awaitable<void> leave_chat(std::string link);
    awaitable<void> leave_chat(int64_t chat_id);

    // Layer 230-237: Channels news, share themes, AI compose, transcription & no-paid tokens
    awaitable<std::shared_ptr<api::IUpdates>> edit_channel_news(
        const std::string& channel_peer, bool news);
    awaitable<std::shared_ptr<api::IExportedNoPaidMessagesToken>> export_no_paid_messages_token(
        bool revoke = false, bool temporary = false);
    awaitable<std::shared_ptr<api::IUser>> import_no_paid_messages_token(
        const std::string& user_peer, const std::string& token);
    awaitable<bool> set_share_theme(
        const std::string& peer, std::shared_ptr<api::IShareTheme> theme);
    awaitable<std::shared_ptr<api::IShareThemeBackdrops>> get_share_theme_backdrops(
        int32_t hash = 0);
    awaitable<bool> set_ai_compose_chat_style(
        const std::string& peer, std::shared_ptr<api::IInputAiComposeStyle> style = nullptr);
    awaitable<std::shared_ptr<api::Imessages_TranscribedAudio>> transcribe_audio_file(
        const std::string& file_path);
    awaitable<std::vector<std::string>> get_transcription_langs(
        const std::string& peer = "");
    awaitable<std::vector<std::shared_ptr<api::ITranscriptionModel>>> get_transcription_models(
        int32_t version = 0);
    awaitable<std::vector<std::shared_ptr<api::IVoipModel>>> get_voip_models(
        int32_t version = 0);
    awaitable<bool> report_not_spam(const std::string& peer);
    awaitable<bool> cancel_web_token_authorization(const std::string& web_auth_token);
    awaitable<std::shared_ptr<api::IUpdates>> get_sim_bind_state();
    awaitable<std::shared_ptr<api::IUpdates>> report_sim_state(
        bool sim_present,
        bool sim_changed = false,
        std::shared_ptr<api::IInputSimInfo> sim = nullptr);

    // Layer 230-237: Bot & message widgets, bot usernames, settings & custom verification
    awaitable<std::shared_ptr<api::IUpdates>> send_widget(
        const std::string& peer,
        int32_t width,
        int32_t height,
        const std::string& html,
        const std::string& text = "",
        bool allow_queries = true,
        bool shared_widget = false,
        const std::string& public_data = "",
        const std::string& chat_data = "",
        const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::Imessages_BotWidgetQueryAnswer>> get_bot_widget_query_answer(
        const std::string& peer,
        int32_t msg_id,
        std::shared_ptr<api::IWidgetQueryType> query_type,
        const std::vector<uint8_t>& data);
    awaitable<bool> set_bot_widget_query_answer(
        int64_t query_id, const std::optional<std::string>& result = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> edit_message_widget_data(
        const std::string& peer,
        int32_t msg_id,
        const std::optional<std::string>& public_data = std::nullopt,
        const std::optional<std::string>& chat_data = std::nullopt);
    awaitable<bool> edit_inline_bot_message_widget_data(
        std::shared_ptr<api::IInputBotInlineMessageID> id,
        const std::optional<std::string>& public_data = std::nullopt,
        const std::optional<std::string>& chat_data = std::nullopt);
    awaitable<bool> edit_widget_data(
        int64_t widget_id,
        const std::string& public_data,
        std::optional<int32_t> cache_time = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_WidgetPublicData>> get_widget_public_data(
        const std::string& peer, int32_t msg_id, int64_t hash = 0);
    awaitable<bool> invite_users_to_bot(
        const std::string& bot_peer, const std::vector<std::string>& user_peers);
    awaitable<bool> add_bot_username(const std::string& bot_peer, const std::string& username);
    awaitable<bool> remove_bot_username(const std::string& bot_peer, const std::string& username);
    awaitable<std::shared_ptr<api::IUser>> set_bot_settings(
        const BotSettingsOptions& opts, const std::string& bot_peer = "");
    awaitable<bool> set_custom_verification(
        const std::string& peer,
        bool enabled = true,
        const std::string& custom_description_html = "",
        const std::string& bot_peer = "");
    awaitable<std::shared_ptr<api::Imessages_BotWidgetQueryAnswer>> get_profile_widget_query_answer(
        const std::string& bot_peer,
        std::shared_ptr<api::IWidgetQueryType> query_type,
        const std::vector<uint8_t>& data);
    awaitable<bool> edit_profile_widget_data(
        const std::string& public_data,
        std::optional<int32_t> cache_time = std::nullopt);
    awaitable<bool> edit_profile_widget_chat_data(
        const std::string& user_peer, const std::string& chat_data);
    awaitable<std::shared_ptr<api::Imessages_WidgetPublicData>> get_profile_widget_public_data(
        const std::string& bot_peer, int64_t hash = 0);

    // Layer 230-237: Currency rates, crypto onramp & onchain StarGifts
    awaitable<std::shared_ptr<api::Ipayments_CurrencyRates>> get_currency_rates();
    awaitable<std::vector<std::shared_ptr<api::IOnrampProviderInfo>>> get_onramp_providers(
        const std::string& crypto_currency = "");
    awaitable<std::vector<std::string>> get_onramp_base_currencies(
        const std::string& provider, const std::string& crypto_currency);
    awaitable<std::shared_ptr<api::IOnrampAvailability>> get_onramp_availability(
        const std::string& provider,
        const std::string& crypto_currency,
        const std::string& base_currency = "");
    awaitable<std::shared_ptr<api::IOnrampLimits>> get_onramp_limits(
        const std::string& provider,
        const std::string& crypto_currency,
        const std::string& base_currency,
        const std::string& payment_method = "");
    awaitable<std::shared_ptr<api::IOnrampQuote>> get_onramp_quote(
        const api::payments_getOnrampQuote& req);
    awaitable<std::shared_ptr<api::IOnrampSession>> create_onramp_session(
        const api::payments_createOnrampSession& req);
    awaitable<bool> withdraw_star_gift(
        std::shared_ptr<api::IInputSavedStarGift> stargift,
        const std::vector<uint8_t>& tmp_password,
        bool keep_on_profile = true);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftDepositPayload>> deposit_star_gift(
        const std::string& peer, const std::string& slug, bool hide_sender = false);
    awaitable<bool> display_star_gift(
        const std::string& slug, const std::string& peer = "");
    awaitable<bool> delete_star_gift(std::shared_ptr<api::IInputSavedStarGift> stargift);
    awaitable<bool> withdraw_stars_revenue_to_wallet(
        const std::string& peer,
        const std::vector<uint8_t>& tmp_password,
        std::optional<int64_t> amount = std::nullopt,
        bool ton = false);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainSalePayload>> buy_star_gift_onchain(
        const std::string& slug,
        int64_t expected_amount,
        const std::string& peer = "",
        const std::string& message_html = "",
        bool show_name = false);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainSalePayload>> update_star_gift_onchain_price(
        const std::string& slug, int64_t amount);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainSalePayload>> cancel_star_gift_onchain_sale(
        const std::string& slug);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainOfferTx>> send_star_gift_onchain_offer(
        const std::string& slug, int64_t amount, int32_t duration);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainOfferTx>> accept_star_gift_onchain_offer(
        int32_t offer_msg_id);
    awaitable<std::shared_ptr<api::IUpdates>> decline_star_gift_onchain_offer(
        int32_t offer_msg_id);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainOfferTx>> cancel_star_gift_onchain_offer(
        int32_t offer_msg_id);
    awaitable<std::shared_ptr<api::Ipayments_ResaleStarGifts>> get_resale_star_gifts_merged(
        const std::vector<int64_t>& gift_ids,
        const std::string& query = "",
        const std::string& offset = "",
        int32_t limit = 50,
        bool sort_by_price = false,
        bool sort_by_num = false,
        bool sort_desc = false,
        bool stars_only = false,
        bool ton_only = false);

    // Layer 230-237: TON Wallet, TON Connect, Staking & Toncenter
    awaitable<std::shared_ptr<api::Itoncenter_ApiResponse>> toncenter_request(
        const std::string& endpoint,
        bool post = false,
        const std::string& query = "",
        const std::string& payload = "");
    awaitable<std::shared_ptr<api::Itoncenter_StreamingUrl>> toncenter_streaming_url();
    awaitable<std::shared_ptr<api::IWalletState>> get_wallet_state();
    awaitable<std::shared_ptr<api::Iwallet_UserAddresses>> get_wallet_user_addresses(
        const std::vector<std::string>& user_peers,
        const std::vector<std::string>& addresses = {},
        bool force = false);
    awaitable<std::shared_ptr<api::Iwallet_Transactions>> get_wallet_transactions(
        const std::string& offset = "",
        int32_t limit = 20,
        bool inbound = true,
        bool outbound = true);
    awaitable<std::shared_ptr<api::Iwallet_Transactions>> get_wallet_transactions_by_ids(
        const std::vector<std::string>& ids);
    awaitable<std::shared_ptr<api::Iwallet_Transactions>> get_wallet_transactions_by_msg_hash(
        const std::vector<std::string>& msg_hashes);
    awaitable<std::shared_ptr<api::Iwallet_ExistingBalance>> get_wallet_existing_balance();
    awaitable<std::shared_ptr<api::Iwallet_NftItems>> get_wallet_nfts(
        const std::string& offset = "", int32_t limit = 20);
    awaitable<std::shared_ptr<api::IUpdates>> wallet_send_transfer(
        const std::string& to_user_peer,
        const std::vector<uint8_t>& data_normal,
        const std::optional<std::vector<uint8_t>>& data_gasless = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> get_wallet_gasless_info();
    awaitable<std::shared_ptr<api::Iwallet_StakingInfo>> get_wallet_staking_info();
    awaitable<std::shared_ptr<api::Iwallet_StakingPrepared>> wallet_stake(
        int64_t amount, bool stake_all = false);
    awaitable<std::shared_ptr<api::Iwallet_StakingPrepared>> wallet_unstake(
        int64_t amount, bool withdraw_all = false);
    awaitable<std::shared_ptr<api::Iwallet_Card>> wallet_set_card_stickers(
        const std::vector<std::shared_ptr<api::IInputWalletCardSticker>>& stickers,
        const std::string& bg_nft_address = "");
    awaitable<std::shared_ptr<api::ITonConnectSession>> ton_connect_create_session(
        const std::string& dapp_client_id, const std::string& manifest_url);
    awaitable<std::shared_ptr<api::Iwallet_TonConnectSessions>> ton_connect_get_sessions();
    awaitable<std::shared_ptr<api::Iwallet_TonConnectPending>> ton_connect_get_pending(
        const std::string& dapp_client_id = "",
        std::optional<int64_t> session_id = std::nullopt);
    awaitable<bool> ton_connect_close_session(
        int64_t session_id,
        const std::optional<std::vector<uint8_t>>& body = std::nullopt);

    // Layer 230-237: Channels Feed & For You Feed
    awaitable<std::shared_ptr<api::Ifeed_FeedMessages>> get_feed(
        int32_t filter_id = 0,
        int32_t limit = 20,
        int32_t add_offset = 0,
        int64_t hash = 0,
        std::shared_ptr<api::IFeedPosition> offset_position = nullptr);
    awaitable<std::shared_ptr<api::IUpdates>> read_feed(
        int32_t filter_id, std::shared_ptr<api::IFeedPosition> max_position);
    awaitable<std::shared_ptr<api::Ifeed_ForYouFeed>> get_for_you_feed(
        const std::string& query = "", int32_t limit = 20, bool refresh = false);
    awaitable<std::shared_ptr<api::Ifeed_InterestCategories>> get_feed_interest_categories(
        int64_t hash = 0);
    awaitable<bool> set_feed_interest_categories(const std::vector<int32_t>& category_ids);
    awaitable<bool> like_feed_post(const std::string& peer, int32_t msg_id);
    awaitable<bool> dislike_feed_post(const std::string& peer, int32_t msg_id);
    awaitable<std::shared_ptr<api::Imessages_SponsoredMessages>> get_feed_sponsored_messages(
        bool for_you = true);
    awaitable<std::shared_ptr<api::IFeedSettings>> get_feed_settings();
    awaitable<std::shared_ptr<api::IFeedSettings>> set_feed_selected_tab(bool open_added);
    awaitable<std::shared_ptr<api::IFeedSettings>> set_feed_expanded_view(bool expanded_view);
    awaitable<std::shared_ptr<api::IFeedSettings>> set_feed_for_you_settings(
        const std::optional<std::string>& translate_to_lang = std::nullopt,
        const std::optional<std::vector<std::string>>& do_not_translate_langs = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_TranslatedText>> feed_translate_posts(
        const std::vector<std::shared_ptr<api::IInputFeedPost>>& posts,
        const std::string& to_lang);
    awaitable<std::shared_ptr<api::Ifeed_HiddenChannels>> get_feed_hidden_channels(
        const std::string& query = "",
        const std::string& offset = "",
        int32_t limit = 50);
    awaitable<bool> set_feed_channel_hidden(
        const std::string& channel_peer, bool hidden);

    // Media helpers
    media::FileManager file_manager();
    awaitable<std::shared_ptr<api::IInputFile>> upload_file(const std::string& file_path);

    awaitable<void> send_file(
        std::shared_ptr<api::IInputPeer> peer,
        const std::string& file_path,
        const std::string& caption = "",
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt,
        bool as_photo = false);
    awaitable<void> send_file(
        const std::string& peer,
        const std::string& file_path,
        const std::string& caption = "",
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt,
        bool as_photo = false);
    awaitable<void> send_file(
        int64_t peer_id,
        const std::string& file_path,
        const std::string& caption = "",
        std::optional<std::vector<std::vector<InlineButton>>> keyboard = std::nullopt,
        bool as_photo = false);
    awaitable<void> send_file(
        const std::string& peer,
        const std::string& file_path,
        std::optional<std::vector<std::vector<InlineButton>>> keyboard);
    awaitable<void> send_file(
        int64_t peer_id,
        const std::string& file_path,
        std::optional<std::vector<std::vector<InlineButton>>> keyboard);
    awaitable<void> send_file(const std::string& peer, const std::string& file_path, bool as_photo);
    awaitable<void> send_file(int64_t peer_id, const std::string& file_path, bool as_photo);
    awaitable<void> send_file(const std::string& peer, const std::string& file_path, const std::string& caption, bool as_photo);
    awaitable<void> send_file(int64_t peer_id, const std::string& file_path, const std::string& caption, bool as_photo);

    awaitable<void> download_media(std::shared_ptr<api::IInputFileLocation> loc, const std::string& dest_path);
    awaitable<void> download_media(std::shared_ptr<api::IMessageMedia> media, const std::string& dest_path = "");
    awaitable<void> download_media(std::shared_ptr<api::IDocument> doc, const std::string& dest_path = "");
    awaitable<void> download_media(std::shared_ptr<api::IPhoto> photo, const std::string& dest_path = "");
    awaitable<void> download_media(const api::message& msg, const std::string& dest_path = "");
    awaitable<void> download_media(std::shared_ptr<api::IMessage> msg, const std::string& dest_path = "");
    awaitable<void> download_file(std::shared_ptr<api::IInputFileLocation> loc, const std::string& dest_path);

    // Language packs
    awaitable<std::shared_ptr<api::ILangPackDifference>> get_lang_pack(
        const std::string& lang_pack, const std::string& lang_code);
    awaitable<std::vector<std::shared_ptr<api::ILangPackString>>> get_lang_pack_strings(
        const std::string& lang_pack,
        const std::string& lang_code,
        const std::vector<std::string>& keys);
    awaitable<std::shared_ptr<api::ILangPackDifference>> get_lang_pack_difference(
        const std::string& lang_pack, const std::string& lang_code, int32_t from_version);
    awaitable<std::vector<std::shared_ptr<api::ILangPackLanguage>>> get_lang_pack_languages(
        const std::string& lang_pack);
    awaitable<std::shared_ptr<api::ILangPackLanguage>> get_lang_pack_language(
        const std::string& lang_pack, const std::string& lang_code);

    // Chatlist folder invites
    awaitable<std::shared_ptr<api::Ichatlists_ExportedChatlistInvite>> export_chatlist_invite(
        int32_t filter_id, const std::string& title, const std::vector<std::string>& peers);
    awaitable<bool> delete_exported_chatlist_invite(int32_t filter_id, const std::string& slug);
    awaitable<std::shared_ptr<api::IExportedChatlistInvite>> edit_exported_chatlist_invite(
        int32_t filter_id,
        const std::string& slug,
        const std::optional<std::string>& title = std::nullopt,
        const std::optional<std::vector<std::string>>& peers = std::nullopt);
    awaitable<std::shared_ptr<api::Ichatlists_ExportedInvites>> get_exported_chatlist_invites(
        int32_t filter_id);
    awaitable<std::shared_ptr<api::Ichatlists_ChatlistInvite>> check_chatlist_invite(
        const std::string& slug);
    awaitable<std::shared_ptr<api::IUpdates>> join_chatlist_invite(
        const std::string& slug, const std::vector<std::string>& peers);
    awaitable<std::shared_ptr<api::Ichatlists_ChatlistUpdates>> get_chatlist_updates(
        int32_t filter_id);
    awaitable<std::shared_ptr<api::IUpdates>> join_chatlist_updates(
        int32_t filter_id, const std::vector<std::string>& peers);
    awaitable<bool> hide_chatlist_updates(int32_t filter_id);
    awaitable<std::vector<std::shared_ptr<api::IPeer>>> get_leave_chatlist_suggestions(
        int32_t filter_id);
    awaitable<std::shared_ptr<api::IUpdates>> leave_chatlist(
        int32_t filter_id, const std::vector<std::string>& peers);

    // Fragment collectibles
    awaitable<std::shared_ptr<api::Ifragment_CollectibleInfo>> get_fragment_collectible_info(
        const std::string& username_or_phone);

    // AI Compose tones
    awaitable<std::shared_ptr<api::IAiComposeTone>> create_ai_compose_tone(
        const std::string& title,
        const std::string& prompt,
        int64_t emoji_id = 0,
        bool display_author = false);
    awaitable<std::shared_ptr<api::IAiComposeTone>> update_ai_compose_tone(
        const std::shared_ptr<api::IInputAiComposeTone>& tone,
        const std::optional<bool>& display_author = std::nullopt,
        const std::optional<int64_t>& emoji_id = std::nullopt,
        const std::optional<std::string>& title = std::nullopt,
        const std::optional<std::string>& prompt = std::nullopt);
    awaitable<bool> save_ai_compose_tone(
        const std::shared_ptr<api::IInputAiComposeTone>& tone, bool unsave = false);
    awaitable<bool> delete_ai_compose_tone(const std::shared_ptr<api::IInputAiComposeTone>& tone);
    awaitable<std::shared_ptr<api::Iaicompose_Tones>> get_ai_compose_tone(
        const std::shared_ptr<api::IInputAiComposeTone>& tone);
    awaitable<std::shared_ptr<api::Iaicompose_Tones>> get_ai_compose_tones(int64_t hash = 0);
    awaitable<std::shared_ptr<api::IAiComposeToneExample>> get_ai_compose_tone_example(
        const std::shared_ptr<api::IInputAiComposeTone>& tone, int32_t num = 0);

    // Communities
    awaitable<std::shared_ptr<api::IUpdates>> create_community(
        const std::string& title,
        const std::string& peer,
        const std::optional<std::string>& about = std::nullopt,
        bool hidden = false);
    awaitable<bool> toggle_community_peer_link(
        const std::string& community_peer,
        const std::string& peer,
        bool visible = true,
        bool hidden = false,
        bool deleted = false);
    awaitable<std::shared_ptr<api::Imessages_Chats>> get_joined_communities();
    awaitable<std::shared_ptr<api::IUpdates>> toggle_community_collapsed_in_dialogs(
        const std::string& community_peer, bool collapsed);
    awaitable<std::shared_ptr<api::Icommunities_PeerLinkRequests>> get_community_peer_link_requests(
        const std::string& community_peer,
        const std::string& offset = "",
        int32_t limit = 50);
    awaitable<bool> toggle_community_peer_link_request_approval(
        const std::string& community_peer, const std::string& peer, bool reject = false);
    awaitable<bool> toggle_all_community_peer_link_request_approval(
        const std::string& community_peer, bool reject = false);
    awaitable<bool> toggle_community_participant_banned(
        const std::string& community_peer, const std::string& participant_peer, bool unban = false);
    awaitable<std::shared_ptr<api::Icommunities_ParticipantJoinedChats>>
        get_community_participant_joined_chats(
            const std::string& community_peer, const std::string& participant_peer);

    // Ephemeral & welcome messages
    awaitable<std::shared_ptr<api::IUpdates>> send_ephemeral_message(
        const std::string& receiver_peer,
        const std::string& message,
        const MessageSendOptions& opts = {},
        const std::optional<std::string>& chat_peer = std::nullopt,
        std::shared_ptr<api::IInputMedia> media = nullptr,
        std::shared_ptr<api::IInputRichMessage> rich_message = nullptr,
        bool welcome = false,
        bool anchor = false,
        std::optional<int64_t> query_id = std::nullopt,
        std::shared_ptr<api::IInputReplyTo> reply_to = nullptr);
    awaitable<std::shared_ptr<api::IUpdates>> edit_ephemeral_message(
        const std::string& receiver_peer,
        int32_t msg_id,
        const std::optional<std::string>& message = std::nullopt,
        const MessageSendOptions& opts = {},
        const std::optional<std::string>& chat_peer = std::nullopt,
        std::shared_ptr<api::IInputMedia> media = nullptr,
        std::shared_ptr<api::IInputRichMessage> rich_message = nullptr,
        bool welcome = false);
    awaitable<bool> delete_ephemeral_message(
        const std::string& receiver_peer,
        int32_t msg_id,
        const std::optional<std::string>& chat_peer = std::nullopt);
    awaitable<std::shared_ptr<api::IReportResult>> report_ephemeral_message(
        const std::string& peer,
        int32_t msg_id,
        const std::vector<uint8_t>& option,
        const std::string& message = "");
    awaitable<std::shared_ptr<api::Imessages_BotCallbackAnswer>> get_ephemeral_callback_answer(
        const std::string& peer,
        int32_t msg_id,
        const std::optional<std::vector<uint8_t>>& data = std::nullopt);
    awaitable<bool> delete_ephemeral_welcome_message(const std::string& peer, int32_t msg_id);
    awaitable<bool> delete_all_ephemeral_welcome_messages(const std::string& peer);
    awaitable<std::shared_ptr<api::Iephemeral_WelcomeMessages>> get_ephemeral_welcome_messages(
        const std::string& peer, int64_t hash = 0);

    // Extended user & photo operations
    awaitable<bool> set_user_secure_value_errors(
        const std::string& user_peer,
        const std::vector<std::shared_ptr<api::ISecureValueError>>& errors);
    awaitable<std::vector<std::shared_ptr<api::IRequirementToContact>>> get_requirements_to_contact(
        const std::vector<std::string>& user_peers);
    awaitable<std::shared_ptr<api::Iusers_SavedMusic>> get_user_saved_music(
        const std::string& user_peer, int32_t offset = 0, int32_t limit = 50, int64_t hash = 0);
    awaitable<std::shared_ptr<api::Iusers_SavedMusic>> get_user_saved_music_by_id(
        const std::string& user_peer,
        const std::vector<std::shared_ptr<api::IDocument>>& documents);
    awaitable<std::shared_ptr<api::IUpdates>> suggest_user_birthday(
        const std::string& user_peer,
        int32_t day,
        int32_t month,
        std::optional<int32_t> year = std::nullopt);
    awaitable<std::shared_ptr<api::Iphotos_Photo>> update_profile_photo(
        const std::shared_ptr<api::IPhoto>& photo,
        bool fallback = false,
        const std::optional<std::string>& bot_peer = std::nullopt);
    awaitable<std::shared_ptr<api::Iphotos_Photo>> upload_contact_profile_photo(
        const std::string& user_peer,
        const std::string& file_path,
        bool suggest = false,
        bool save = true);

    // Sticker set authoring & management
    awaitable<std::shared_ptr<api::Imessages_StickerSet>> create_sticker_set(
        const std::string& user_peer,
        const std::string& title,
        const std::string& short_name,
        const std::vector<std::shared_ptr<api::IInputStickerSetItem>>& stickers,
        bool masks = false,
        bool emojis = false,
        bool text_color = false,
        const std::shared_ptr<api::IDocument>& thumb = nullptr,
        const std::optional<std::string>& software = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_StickerSet>> add_sticker_to_set(
        const std::string& short_name,
        const std::shared_ptr<api::IInputStickerSetItem>& sticker);
    awaitable<std::shared_ptr<api::Imessages_StickerSet>> remove_sticker_from_set(
        const std::shared_ptr<api::IDocument>& sticker);
    awaitable<std::shared_ptr<api::Imessages_StickerSet>> change_sticker_position(
        const std::shared_ptr<api::IDocument>& sticker, int32_t position);
    awaitable<std::shared_ptr<api::Imessages_StickerSet>> set_sticker_set_thumb(
        const std::string& short_name,
        const std::shared_ptr<api::IDocument>& thumb = nullptr,
        std::optional<int64_t> thumb_document_id = std::nullopt);
    awaitable<bool> check_sticker_short_name(const std::string& short_name);
    awaitable<std::shared_ptr<api::Istickers_SuggestedShortName>> suggest_sticker_short_name(
        const std::string& title);
    awaitable<std::shared_ptr<api::Imessages_StickerSet>> change_sticker(
        const std::shared_ptr<api::IDocument>& sticker,
        const std::optional<std::string>& emoji = std::nullopt,
        std::shared_ptr<api::IMaskCoords> mask_coords = nullptr,
        const std::optional<std::string>& keywords = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_StickerSet>> rename_sticker_set(
        const std::string& short_name, const std::string& title);
    awaitable<bool> delete_sticker_set(const std::string& short_name);
    awaitable<std::shared_ptr<api::Imessages_StickerSet>> replace_sticker(
        const std::shared_ptr<api::IDocument>& sticker,
        const std::shared_ptr<api::IInputStickerSetItem>& new_sticker);

    // Channel, story & poll analytics
    awaitable<std::shared_ptr<api::Istats_BroadcastStats>> get_broadcast_stats(
        const std::string& channel_peer, bool dark = false);
    awaitable<std::shared_ptr<api::IStatsGraph>> load_async_stats_graph(
        const std::string& token, std::optional<int64_t> x = std::nullopt);
    awaitable<std::shared_ptr<api::Istats_MegagroupStats>> get_megagroup_stats(
        const std::string& channel_peer, bool dark = false);
    awaitable<std::shared_ptr<api::Istats_MessageStats>> get_message_stats(
        const std::string& channel_peer, int32_t msg_id, bool dark = false);
    awaitable<std::shared_ptr<api::Istats_PublicForwards>> get_message_public_forwards(
        const std::string& channel_peer,
        int32_t msg_id,
        const std::string& offset = "",
        int32_t limit = 50);
    awaitable<std::shared_ptr<api::Istats_StoryStats>> get_story_stats(
        const std::string& peer, int32_t story_id, bool dark = false);
    awaitable<std::shared_ptr<api::Istats_PublicForwards>> get_story_public_forwards(
        const std::string& peer,
        int32_t story_id,
        const std::string& offset = "",
        int32_t limit = 50);
    awaitable<std::shared_ptr<api::Istats_PollStats>> get_poll_stats(
        const std::string& peer, int32_t msg_id, bool dark = false);

    // Premium boosts list
    awaitable<std::shared_ptr<api::Ipremium_BoostsList>> get_boosts_list(
        const std::string& peer,
        bool gifts = false,
        const std::string& offset = "",
        int32_t limit = 50);
    awaitable<std::shared_ptr<api::Ipremium_BoostsList>> get_user_boosts(
        const std::string& peer, const std::string& user_peer);

    // Wallet recovery, backup, replacement & full TON Connect protocol
    awaitable<std::shared_ptr<api::Iwallet_SecretPhraseParts>> export_wallet_secret_phrase(
        const std::string& password = "");
    awaitable<std::shared_ptr<api::Iwallet_EncryptedSecretPhrasePart>>
        fetch_wallet_encrypted_secret_phrase_part(
            const std::string& token, const std::vector<uint8_t>& public_key);
    awaitable<std::shared_ptr<api::IWalletState>> replace_wallet(
        const std::shared_ptr<api::IInputWalletReplacement>& wallet,
        const std::string& password = "");
    awaitable<std::shared_ptr<api::IWalletState>> disable_wallet_backup(
        const std::string& password = "",
        const std::optional<std::vector<uint8_t>>& new_public_key = std::nullopt,
        std::shared_ptr<api::IWalletOwnershipProof> proof = nullptr);
    awaitable<std::vector<std::shared_ptr<api::Iwallet_HolderDc>>> get_wallet_backup_holder_dcs();
    awaitable<std::shared_ptr<api::IWalletState>> enable_wallet_backup(
        const std::vector<std::vector<uint8_t>>& parts,
        const std::optional<std::vector<uint8_t>>& new_public_key = std::nullopt,
        std::shared_ptr<api::IWalletOwnershipProof> proof = nullptr);
    awaitable<std::shared_ptr<api::Iwallet_ProofChallenge>> get_wallet_proof_challenge();
    awaitable<std::shared_ptr<api::Iwallet_TonConnectChallenge>> ton_connect_register_key(
        int64_t session_id, const std::string& client_id);
    awaitable<bool> ton_connect_submit_connect_result(
        int64_t session_id,
        const std::vector<uint8_t>& challenge_answer,
        const std::vector<uint8_t>& body,
        bool error = false,
        const std::optional<std::string>& trace_id = std::nullopt);
    awaitable<bool> ton_connect_claim_request(
        int64_t session_id,
        int32_t msg_id,
        const std::string& app_request_id,
        bool declined = false,
        const std::optional<std::vector<uint8_t>>& challenge_answer = std::nullopt);
    awaitable<bool> ton_connect_submit_response(
        int64_t session_id,
        int32_t msg_id,
        const std::vector<uint8_t>& body,
        const std::optional<std::string>& trace_id = std::nullopt);
    awaitable<std::shared_ptr<api::ITonConnectNextEventId>> ton_connect_next_event_id(
        int64_t session_id);

    // Extended channel management, recommendations, search & monetization
    awaitable<bool> report_channel_spam(
        const std::string& channel_peer,
        const std::string& participant_peer,
        const std::vector<int32_t>& msg_ids);
    awaitable<std::shared_ptr<api::Ichannels_ChannelParticipant>> get_channel_participant(
        const std::string& channel_peer, const std::string& participant_peer);
    awaitable<std::shared_ptr<api::Imessages_Chats>> get_channels(
        const std::vector<std::string>& channel_peers);
    awaitable<bool> check_channel_username(
        const std::string& channel_peer, const std::string& username);
    awaitable<std::shared_ptr<api::IExportedMessageLink>> export_channel_message_link(
        const std::string& channel_peer,
        int32_t msg_id,
        bool grouped = false,
        bool thread = false);
    awaitable<std::shared_ptr<api::Imessages_Chats>> get_admined_public_channels(
        bool by_location = false,
        bool check_limit = false,
        bool for_personal = false,
        bool for_community_peer = false);
    awaitable<bool> read_channel_message_contents(
        const std::string& channel_peer, const std::vector<int32_t>& msg_ids);
    awaitable<std::shared_ptr<api::IUpdates>> delete_channel_history(
        const std::string& channel_peer, int32_t max_id, bool for_everyone = true);
    awaitable<std::shared_ptr<api::Imessages_Chats>> get_groups_for_discussion();
    awaitable<bool> edit_channel_location(
        const std::string& channel_peer,
        double lat,
        double lng,
        const std::string& address,
        std::optional<int32_t> accuracy_radius = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> convert_to_gigagroup(
        const std::string& channel_peer);
    awaitable<bool> reorder_channel_usernames(
        const std::string& channel_peer, const std::vector<std::string>& order);
    awaitable<bool> toggle_channel_username(
        const std::string& channel_peer, const std::string& username, bool active);
    awaitable<bool> deactivate_all_channel_usernames(const std::string& channel_peer);
    awaitable<bool> report_anti_spam_false_positive(
        const std::string& channel_peer, int32_t msg_id);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_channel_participants_hidden(
        const std::string& channel_peer, bool enabled);
    awaitable<std::shared_ptr<api::IUpdates>> update_channel_color(
        const std::string& channel_peer,
        std::optional<int32_t> color = std::nullopt,
        std::optional<int64_t> background_emoji_id = std::nullopt,
        bool for_profile = false);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_view_forum_as_messages(
        const std::string& channel_peer, bool enabled);
    awaitable<std::shared_ptr<api::Imessages_Chats>> get_channel_recommendations(
        const std::optional<std::string>& channel_peer = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> update_channel_emoji_status(
        const std::string& channel_peer, std::shared_ptr<api::IEmojiStatus> emoji_status);
    awaitable<std::shared_ptr<api::IUpdates>> set_boosts_to_unblock_restrictions(
        const std::string& channel_peer, int32_t boosts);
    awaitable<bool> set_channel_emoji_stickers(
        const std::string& channel_peer, const std::string& short_name);
    awaitable<std::shared_ptr<api::IUpdates>> restrict_sponsored_messages(
        const std::string& channel_peer, bool restricted);
    awaitable<std::shared_ptr<api::Imessages_Messages>> search_channel_posts(
        const std::optional<std::string>& hashtag = std::nullopt,
        const std::optional<std::string>& query = std::nullopt,
        int32_t offset_rate = 0,
        const std::string& offset_peer = "",
        int32_t offset_id = 0,
        int32_t limit = 50,
        std::optional<int64_t> allow_paid_stars = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> update_channel_paid_messages_price(
        const std::string& channel_peer,
        int64_t send_paid_messages_stars,
        bool broadcast_messages_allowed = false);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_channel_autotranslation(
        const std::string& channel_peer, bool enabled);
    awaitable<std::shared_ptr<api::IUser>> get_channel_message_author(
        const std::string& channel_peer, int32_t msg_id);
    awaitable<std::shared_ptr<api::ISearchPostsFlood>> check_search_posts_flood(
        const std::optional<std::string>& query = std::nullopt);
    awaitable<bool> set_channel_main_profile_tab(
        const std::string& channel_peer, std::shared_ptr<api::IProfileTab> tab);

    // Extended bot management, WebView, preview media, star referrals & tokens
    awaitable<std::shared_ptr<api::IDataJSON>> send_bot_custom_request(
        const std::string& custom_method, const std::string& params_json);
    awaitable<bool> answer_bot_webhook_json_query(
        int64_t query_id, const std::string& data_json);
    awaitable<std::shared_ptr<api::IBotMenuButton>> get_bot_menu_button(
        const std::string& user_peer);
    awaitable<bool> set_bot_broadcast_default_admin_rights(const ChatAdminRights& rights);
    awaitable<bool> set_bot_group_default_admin_rights(const ChatAdminRights& rights);
    awaitable<bool> reorder_bot_usernames(
        const std::string& bot_peer, const std::vector<std::string>& order);
    awaitable<bool> toggle_bot_username(
        const std::string& bot_peer, const std::string& username, bool active);
    awaitable<bool> can_bot_send_message(const std::string& bot_peer);
    awaitable<std::shared_ptr<api::IUpdates>> allow_bot_send_message(
        const std::string& bot_peer);
    awaitable<std::shared_ptr<api::IDataJSON>> invoke_webview_custom_method(
        const std::string& bot_peer,
        const std::string& custom_method,
        const std::string& params_json);
    awaitable<std::shared_ptr<api::Ibots_PopularAppBots>> get_popular_app_bots(
        const std::string& offset = "", int32_t limit = 50);
    awaitable<std::shared_ptr<api::IBotPreviewMedia>> add_bot_preview_media(
        const std::string& bot_peer,
        const std::string& lang_code,
        std::shared_ptr<api::IInputMedia> media);
    awaitable<std::shared_ptr<api::IBotPreviewMedia>> edit_bot_preview_media(
        const std::string& bot_peer,
        const std::string& lang_code,
        std::shared_ptr<api::IInputMedia> media,
        std::shared_ptr<api::IInputMedia> new_media);
    awaitable<bool> delete_bot_preview_media(
        const std::string& bot_peer,
        const std::string& lang_code,
        const std::vector<std::shared_ptr<api::IInputMedia>>& media);
    awaitable<bool> reorder_bot_preview_medias(
        const std::string& bot_peer,
        const std::string& lang_code,
        const std::vector<std::shared_ptr<api::IInputMedia>>& order);
    awaitable<std::shared_ptr<api::Ibots_PreviewInfo>> get_bot_preview_info(
        const std::string& bot_peer, const std::string& lang_code);
    awaitable<std::vector<std::shared_ptr<api::IBotPreviewMedia>>> get_bot_preview_medias(
        const std::string& bot_peer);
    awaitable<bool> update_user_emoji_status_from_bot(
        const std::string& user_peer, std::shared_ptr<api::IEmojiStatus> emoji_status);
    awaitable<bool> toggle_user_emoji_status_permission(
        const std::string& bot_peer, bool enabled);
    awaitable<bool> check_bot_download_file_params(
        const std::string& bot_peer,
        const std::string& file_name,
        const std::string& url);
    awaitable<std::vector<std::shared_ptr<api::IUser>>> get_admined_bots();
    awaitable<std::shared_ptr<api::IStarRefProgram>> update_bot_star_ref_program(
        const std::string& bot_peer,
        int32_t commission_permille,
        std::optional<int32_t> duration_months = std::nullopt);
    awaitable<std::shared_ptr<api::Iusers_Users>> get_bot_recommendations(
        const std::string& bot_peer);
    awaitable<bool> check_bot_username(const std::string& username, bool additional = false);
    awaitable<std::shared_ptr<api::IUser>> create_bot(
        const std::string& name,
        const std::string& username,
        const std::string& manager_peer,
        bool via_deeplink = false);
    awaitable<std::shared_ptr<api::Ibots_ExportedBotToken>> export_bot_token(
        const std::string& bot_peer, bool revoke = false);
    awaitable<std::shared_ptr<api::Ibots_RequestedButton>> request_webview_button(
        const std::string& user_peer, std::shared_ptr<api::IKeyboardButton> button);
    awaitable<std::shared_ptr<api::IKeyboardButton>> get_requested_webview_button(
        const std::string& bot_peer, const std::string& webapp_req_id);
    awaitable<std::shared_ptr<api::Ibots_AccessSettings>> get_bot_access_settings(
        const std::string& bot_peer);
    awaitable<bool> edit_bot_access_settings(
        const std::string& bot_peer,
        bool restricted,
        const std::optional<std::vector<std::string>>& add_users = std::nullopt);
    awaitable<bool> set_join_chat_bot_results(
        int64_t query_id, std::shared_ptr<api::IJoinChatBotResult> result);

    // Extended contacts, close friends, notes, birthdays & top peers
    awaitable<std::vector<int32_t>> get_contact_ids(int64_t hash = 0);
    awaitable<bool> delete_contacts_by_phones(const std::vector<std::string>& phones);
    awaitable<std::shared_ptr<api::Icontacts_TopPeers>> get_top_peers(
        bool correspondents = true,
        bool bots_pm = false,
        bool bots_inline = false,
        bool phone_calls = false,
        bool forward_users = false,
        bool forward_chats = false,
        bool groups = true,
        bool channels = true,
        bool bots_app = false,
        bool bots_guestchat = false,
        int32_t offset = 0,
        int32_t limit = 50,
        int64_t hash = 0);
    awaitable<bool> reset_top_peer_rating(
        std::shared_ptr<api::ITopPeerCategory> category, const std::string& peer);
    awaitable<bool> reset_saved_contacts();
    awaitable<std::vector<std::shared_ptr<api::ISavedContact>>> get_saved_contacts();
    awaitable<bool> toggle_top_peers(bool enabled);
    awaitable<std::shared_ptr<api::IUpdates>> add_user_contact(
        const std::string& user_peer,
        const std::string& first_name,
        const std::string& last_name = "",
        const std::string& phone = "",
        bool add_phone_privacy_exception = false,
        const std::string& note_html = "");
    awaitable<std::shared_ptr<api::IUpdates>> accept_contact(const std::string& user_peer);
    awaitable<std::shared_ptr<api::IUpdates>> get_located_contacts(
        double lat,
        double lng,
        std::optional<int32_t> accuracy_radius = std::nullopt,
        std::optional<int32_t> self_expires = std::nullopt,
        bool background = false);
    awaitable<std::shared_ptr<api::IUpdates>> block_from_replies(
        int32_t msg_id,
        bool delete_message = true,
        bool delete_history = false,
        bool report_spam = true);
    awaitable<std::shared_ptr<api::Icontacts_ResolvedPeer>> resolve_phone(
        const std::string& phone);
    awaitable<std::shared_ptr<api::IExportedContactToken>> export_contact_token();
    awaitable<std::shared_ptr<api::IUser>> import_contact_token(const std::string& token);
    awaitable<bool> edit_close_friends(const std::vector<int64_t>& user_ids);
    awaitable<bool> set_blocked_peers(
        const std::vector<std::string>& peers,
        int32_t limit = 0,
        bool my_stories_from = false);
    awaitable<std::shared_ptr<api::Icontacts_ContactBirthdays>> get_contact_birthdays();
    awaitable<std::shared_ptr<api::Icontacts_SponsoredPeers>> get_sponsored_peers(
        const std::string& query);
    awaitable<bool> update_contact_note(const std::string& user_peer, const std::string& note_html);

    // Extended stories, albums, stealth mode, reactions & live stories
    awaitable<std::shared_ptr<api::Istories_CanSendStoryCount>> can_send_story(
        const std::string& peer = "me");
    awaitable<std::shared_ptr<api::IUpdates>> edit_story(
        const std::string& peer,
        int32_t story_id,
        std::shared_ptr<api::IInputMedia> media = nullptr,
        const std::optional<std::string>& caption = std::nullopt,
        const MessageSendOptions& opts = {},
        const std::optional<std::vector<std::shared_ptr<api::IMediaArea>>>& media_areas = std::nullopt,
        const std::optional<std::vector<std::shared_ptr<api::IInputPrivacyRule>>>& privacy_rules =
            std::nullopt,
        const std::shared_ptr<api::IDocument>& music = nullptr);
    awaitable<std::vector<int32_t>> toggle_stories_pinned(
        const std::string& peer, const std::vector<int32_t>& story_ids, bool pinned);
    awaitable<std::shared_ptr<api::Istories_AllStories>> get_all_stories(
        bool next = false, bool hidden = false, const std::optional<std::string>& state = std::nullopt);
    awaitable<std::shared_ptr<api::Istories_Stories>> get_pinned_stories(
        const std::string& peer, int32_t offset_id = 0, int32_t limit = 50);
    awaitable<std::shared_ptr<api::Istories_Stories>> get_stories_archive(
        const std::string& peer, int32_t offset_id = 0, int32_t limit = 50);
    awaitable<std::shared_ptr<api::Istories_Stories>> get_stories_by_id(
        const std::string& peer, const std::vector<int32_t>& story_ids);
    awaitable<bool> toggle_all_stories_hidden(bool hidden);
    awaitable<bool> increment_story_views(
        const std::string& peer, const std::vector<int32_t>& story_ids);
    awaitable<std::shared_ptr<api::Istories_StoryViewsList>> get_story_views_list(
        const std::string& peer,
        int32_t story_id,
        const std::string& offset = "",
        int32_t limit = 50,
        const std::optional<std::string>& query = std::nullopt,
        bool just_contacts = false,
        bool reactions_first = false,
        bool forwards_first = false);
    awaitable<std::shared_ptr<api::Istories_StoryViews>> get_stories_views(
        const std::string& peer, const std::vector<int32_t>& story_ids);
    awaitable<std::shared_ptr<api::IExportedStoryLink>> export_story_link(
        const std::string& peer, int32_t story_id);
    awaitable<std::shared_ptr<api::IReportResult>> report_stories(
        const std::string& peer,
        const std::vector<int32_t>& story_ids,
        const std::vector<uint8_t>& option,
        const std::string& message = "");
    awaitable<std::shared_ptr<api::IUpdates>> activate_stories_stealth_mode(
        bool past = true, bool future = true);
    awaitable<std::shared_ptr<api::IUpdates>> get_all_read_peer_stories();
    awaitable<std::vector<std::shared_ptr<api::IRecentStory>>> get_peer_stories_max_ids(
        const std::vector<std::string>& peers);
    awaitable<std::shared_ptr<api::Imessages_Chats>> get_chats_to_send_stories();
    awaitable<bool> toggle_peer_stories_hidden(const std::string& peer, bool hidden);
    awaitable<std::shared_ptr<api::Istories_StoryReactionsList>> get_story_reactions_list(
        const std::string& peer,
        int32_t story_id,
        std::shared_ptr<api::IReaction> reaction = nullptr,
        const std::optional<std::string>& offset = std::nullopt,
        int32_t limit = 50,
        bool forwards_first = false);
    awaitable<bool> toggle_stories_pinned_to_top(
        const std::string& peer, const std::vector<int32_t>& story_ids);
    awaitable<std::shared_ptr<api::Istories_FoundStories>> search_story_posts(
        const std::optional<std::string>& hashtag = std::nullopt,
        std::shared_ptr<api::IMediaArea> area = nullptr,
        const std::optional<std::string>& peer = std::nullopt,
        const std::string& offset = "",
        int32_t limit = 50);
    awaitable<std::shared_ptr<api::IStoryAlbum>> create_story_album(
        const std::string& peer, const std::string& title, const std::vector<int32_t>& stories);
    awaitable<std::shared_ptr<api::IStoryAlbum>> update_story_album(
        const std::string& peer,
        int32_t album_id,
        const std::optional<std::string>& title = std::nullopt,
        const std::optional<std::vector<int32_t>>& delete_stories = std::nullopt,
        const std::optional<std::vector<int32_t>>& add_stories = std::nullopt,
        const std::optional<std::vector<int32_t>>& order = std::nullopt);
    awaitable<bool> reorder_story_albums(
        const std::string& peer, const std::vector<int32_t>& order);
    awaitable<bool> delete_story_album(const std::string& peer, int32_t album_id);
    awaitable<std::shared_ptr<api::Istories_Albums>> get_story_albums(
        const std::string& peer, int64_t hash = 0);
    awaitable<std::shared_ptr<api::Istories_Stories>> get_story_album_stories(
        const std::string& peer, int32_t album_id, int32_t offset = 0, int32_t limit = 50);
    awaitable<std::shared_ptr<api::IUpdates>> start_live_story(
        const std::string& peer,
        const std::optional<std::string>& caption = std::nullopt,
        const MessageSendOptions& opts = {},
        std::vector<std::shared_ptr<api::IInputPrivacyRule>> privacy_rules = {},
        bool pinned = false,
        bool noforwards = false,
        bool rtmp_stream = false,
        std::optional<bool> messages_enabled = std::nullopt,
        std::optional<int64_t> send_paid_messages_stars = std::nullopt);

    // Server help, configuration, promo, colors, countries & deep links
    awaitable<std::shared_ptr<api::INearestDc>> get_nearest_dc();
    awaitable<std::shared_ptr<api::Ihelp_AppUpdate>> get_app_update(const std::string& source = "");
    awaitable<std::shared_ptr<api::Ihelp_InviteText>> get_invite_text();
    awaitable<std::shared_ptr<api::Ihelp_Support>> get_support();
    awaitable<bool> set_bot_updates_status(int32_t pending_updates_count, const std::string& message);
    awaitable<std::shared_ptr<api::ICdnConfig>> get_cdn_config();
    awaitable<std::shared_ptr<api::Ihelp_RecentMeUrls>> get_recent_me_urls(
        const std::string& referer = "");
    awaitable<std::shared_ptr<api::Ihelp_TermsOfServiceUpdate>> get_terms_of_service_update();
    awaitable<bool> accept_terms_of_service(const std::string& id_json);
    awaitable<std::shared_ptr<api::Ihelp_DeepLinkInfo>> get_deep_link_info(const std::string& path);
    awaitable<std::shared_ptr<api::Ihelp_AppConfig>> get_app_config(int32_t hash = 0);
    awaitable<bool> save_app_log(const std::vector<std::shared_ptr<api::IInputAppEvent>>& events);
    awaitable<std::shared_ptr<api::Ihelp_PassportConfig>> get_passport_config(int32_t hash = 0);
    awaitable<std::shared_ptr<api::Ihelp_SupportName>> get_support_name();
    awaitable<std::shared_ptr<api::Ihelp_UserInfo>> get_help_user_info(
        const std::string& user_peer);
    awaitable<std::shared_ptr<api::Ihelp_UserInfo>> edit_help_user_info(
        const std::string& user_peer,
        const std::string& message,
        const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::Ihelp_PromoData>> get_promo_data();
    awaitable<bool> hide_promo_data(const std::string& peer);
    awaitable<bool> dismiss_suggestion(const std::string& peer, const std::string& suggestion);
    awaitable<std::shared_ptr<api::Ihelp_CountriesList>> get_countries_list(
        const std::string& lang_code = "en", int32_t hash = 0);
    awaitable<std::shared_ptr<api::Ihelp_PremiumPromo>> get_premium_promo();
    awaitable<std::shared_ptr<api::Ihelp_PeerColors>> get_peer_colors(int32_t hash = 0);
    awaitable<std::shared_ptr<api::Ihelp_PeerColors>> get_peer_profile_colors(int32_t hash = 0);
    awaitable<std::shared_ptr<api::Ihelp_TimezonesList>> get_timezones_list(int32_t hash = 0);

    // Extended auth recovery, resend/cancel code, passkeys & temp keys
    awaitable<std::shared_ptr<api::Iauth_PasswordRecovery>> request_password_recovery();
    awaitable<std::shared_ptr<api::Iauth_Authorization>> recover_password(
        const std::string& code,
        std::shared_ptr<api::Iaccount_PasswordInputSettings> new_settings = nullptr);
    awaitable<std::shared_ptr<api::Iauth_SentCode>> resend_auth_code(
        const std::string& phone_number,
        const std::string& phone_code_hash,
        const std::optional<std::string>& reason = std::nullopt);
    awaitable<bool> cancel_auth_code(
        const std::string& phone_number, const std::string& phone_code_hash);
    awaitable<bool> drop_temp_auth_keys(const std::vector<int64_t>& except_auth_keys = {});
    awaitable<std::shared_ptr<api::Iauth_LoginToken>> import_login_token(
        const std::vector<uint8_t>& token);
    awaitable<bool> check_recovery_password(const std::string& code);
    awaitable<std::shared_ptr<api::Iauth_Authorization>> import_web_token_authorization(
        int32_t api_id, const std::string& api_hash, const std::string& web_auth_token);
    awaitable<bool> request_firebase_sms(
        const std::string& phone_number,
        const std::string& phone_code_hash,
        const std::optional<std::string>& safety_net_token = std::nullopt,
        const std::optional<std::string>& play_integrity_token = std::nullopt,
        const std::optional<std::string>& ios_push_secret = std::nullopt);
    awaitable<std::shared_ptr<api::Iauth_SentCode>> reset_login_email(
        const std::string& phone_number, const std::string& phone_code_hash);
    awaitable<bool> report_missing_auth_code(
        const std::string& phone_number,
        const std::string& phone_code_hash,
        const std::string& mnc);
    awaitable<std::shared_ptr<api::Iauth_SentCode>> check_paid_auth(
        const std::string& phone_number,
        const std::string& phone_code_hash,
        int64_t form_id);
    awaitable<std::shared_ptr<api::Iauth_PasskeyLoginOptions>> init_passkey_login(
        int32_t api_id, const std::string& api_hash);
    awaitable<std::shared_ptr<api::Iauth_Authorization>> finish_passkey_login(
        std::shared_ptr<api::IInputPasskeyCredential> credential,
        std::optional<int32_t> from_dc_id = std::nullopt,
        std::optional<int64_t> from_auth_key_id = std::nullopt);

    // Peer-to-peer SMS relay jobs
    awaitable<std::shared_ptr<api::Ismsjobs_EligibilityToJoin>> is_eligible_for_sms_jobs();
    awaitable<bool> join_sms_jobs();
    awaitable<bool> leave_sms_jobs();
    awaitable<bool> update_sms_jobs_settings(bool allow_international);
    awaitable<std::shared_ptr<api::Ismsjobs_Status>> get_sms_jobs_status();
    awaitable<std::shared_ptr<api::ISmsJob>> get_sms_job(const std::string& job_id);
    awaitable<bool> finish_sms_job(
        const std::string& job_id, const std::optional<std::string>& error = std::nullopt);

    // Full payments, Stars subscriptions/revenue, StarGifts, auctions & crafting
    awaitable<std::shared_ptr<api::Ipayments_PaymentForm>> get_payment_form(
        std::shared_ptr<api::IInputInvoice> invoice,
        const std::optional<std::string>& theme_params_json = std::nullopt);
    awaitable<std::shared_ptr<api::Ipayments_PaymentReceipt>> get_payment_receipt(
        const std::string& peer, int32_t msg_id);
    awaitable<std::shared_ptr<api::Ipayments_ValidatedRequestedInfo>> validate_requested_info(
        std::shared_ptr<api::IInputInvoice> invoice,
        std::shared_ptr<api::IPaymentRequestedInfo> info,
        bool save = false);
    awaitable<std::shared_ptr<api::Ipayments_PaymentResult>> send_payment_form(
        int64_t form_id,
        std::shared_ptr<api::IInputInvoice> invoice,
        std::shared_ptr<api::IInputPaymentCredentials> credentials,
        const std::optional<std::string>& requested_info_id = std::nullopt,
        const std::optional<std::string>& shipping_option_id = std::nullopt,
        std::optional<int64_t> tip_amount = std::nullopt);
    awaitable<std::shared_ptr<api::Ipayments_SavedInfo>> get_saved_payment_info();
    awaitable<bool> clear_saved_payment_info(bool credentials = true, bool info = true);
    awaitable<std::shared_ptr<api::Ipayments_BankCardData>> get_bank_card_data(
        const std::string& card_number);
    awaitable<std::shared_ptr<api::Ipayments_ExportedInvoice>> export_invoice(
        std::shared_ptr<api::IInputMedia> invoice_media);
    awaitable<std::shared_ptr<api::IUpdates>> assign_app_store_transaction(
        const std::vector<uint8_t>& receipt,
        std::shared_ptr<api::IInputStorePaymentPurpose> purpose);
    awaitable<std::shared_ptr<api::IUpdates>> assign_play_market_transaction(
        const std::string& receipt_json,
        std::shared_ptr<api::IInputStorePaymentPurpose> purpose);
    awaitable<std::vector<std::shared_ptr<api::IPremiumGiftCodeOption>>>
        get_premium_gift_code_options(const std::optional<std::string>& boost_peer = std::nullopt);
    awaitable<std::shared_ptr<api::Ipayments_CheckedGiftCode>> check_gift_code(
        const std::string& slug);
    awaitable<std::shared_ptr<api::IUpdates>> apply_gift_code(const std::string& slug);
    awaitable<std::shared_ptr<api::Ipayments_GiveawayInfo>> get_giveaway_info(
        const std::string& peer, int32_t msg_id);
    awaitable<std::shared_ptr<api::IUpdates>> launch_prepaid_giveaway(
        const std::string& peer,
        int64_t giveaway_id,
        std::shared_ptr<api::IInputStorePaymentPurpose> purpose);
    awaitable<std::vector<std::shared_ptr<api::IStarsTopupOption>>> get_stars_topup_options();
    awaitable<std::shared_ptr<api::Ipayments_StarsStatus>> get_stars_transactions(
        const std::string& peer = "me",
        const std::string& offset = "",
        int32_t limit = 50,
        bool inbound = false,
        bool outbound = false,
        bool ascending = false,
        bool ton = false,
        const std::optional<std::string>& subscription_id = std::nullopt);
    awaitable<std::shared_ptr<api::Ipayments_PaymentResult>> send_stars_form(
        int64_t form_id, std::shared_ptr<api::IInputInvoice> invoice);
    awaitable<std::shared_ptr<api::IUpdates>> refund_stars_charge(
        const std::string& user_peer, const std::string& charge_id);
    awaitable<std::shared_ptr<api::Ipayments_StarsRevenueStats>> get_stars_revenue_stats(
        const std::string& peer = "me", bool dark = false, bool ton = false);
    awaitable<std::shared_ptr<api::Ipayments_StarsRevenueWithdrawalUrl>>
        get_stars_revenue_withdrawal_url(
            const std::string& peer,
            const std::string& password,
            std::optional<int64_t> amount = std::nullopt,
            bool ton = false);
    awaitable<std::shared_ptr<api::Ipayments_StarsRevenueAdsAccountUrl>>
        get_stars_revenue_ads_account_url(const std::string& peer = "me");
    awaitable<std::shared_ptr<api::Ipayments_StarsStatus>> get_stars_transactions_by_id(
        const std::string& peer,
        const std::vector<std::shared_ptr<api::IInputStarsTransaction>>& ids,
        bool ton = false);
    awaitable<std::vector<std::shared_ptr<api::IStarsGiftOption>>> get_stars_gift_options(
        const std::optional<std::string>& user_peer = std::nullopt);
    awaitable<std::shared_ptr<api::Ipayments_StarsStatus>> get_stars_subscriptions(
        const std::string& peer = "me",
        const std::string& offset = "",
        bool missing_balance = false);
    awaitable<bool> change_stars_subscription(
        const std::string& peer,
        const std::string& subscription_id,
        std::optional<bool> canceled = std::nullopt);
    awaitable<bool> fulfill_stars_subscription(
        const std::string& peer, const std::string& subscription_id);
    awaitable<std::vector<std::shared_ptr<api::IStarsGiveawayOption>>>
        get_stars_giveaway_options();
    awaitable<bool> save_star_gift(
        std::shared_ptr<api::IInputSavedStarGift> stargift, bool unsave = false);
    awaitable<bool> convert_star_gift(std::shared_ptr<api::IInputSavedStarGift> stargift);
    awaitable<bool> bot_cancel_stars_subscription(
        const std::string& user_peer, const std::string& charge_id, bool restore = false);
    awaitable<std::shared_ptr<api::Ipayments_ConnectedStarRefBots>> get_connected_star_ref_bots(
        const std::string& peer,
        std::optional<int32_t> offset_date = std::nullopt,
        const std::optional<std::string>& offset_link = std::nullopt,
        int32_t limit = 50);
    awaitable<std::shared_ptr<api::Ipayments_ConnectedStarRefBots>> get_connected_star_ref_bot(
        const std::string& peer, const std::string& bot_peer);
    awaitable<std::shared_ptr<api::Ipayments_SuggestedStarRefBots>> get_suggested_star_ref_bots(
        const std::string& peer,
        const std::string& offset = "",
        int32_t limit = 50,
        bool order_by_revenue = false,
        bool order_by_date = false);
    awaitable<std::shared_ptr<api::Ipayments_ConnectedStarRefBots>> connect_star_ref_bot(
        const std::string& peer, const std::string& bot_peer);
    awaitable<std::shared_ptr<api::Ipayments_ConnectedStarRefBots>> edit_connected_star_ref_bot(
        const std::string& peer, const std::string& link, bool revoked = false);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftUpgradePreview>> get_star_gift_upgrade_preview(
        int64_t gift_id);
    awaitable<std::shared_ptr<api::IUpdates>> upgrade_star_gift(
        std::shared_ptr<api::IInputSavedStarGift> stargift, bool keep_original_details = false);
    awaitable<std::shared_ptr<api::IUpdates>> transfer_star_gift(
        std::shared_ptr<api::IInputSavedStarGift> stargift, const std::string& to_peer);
    awaitable<std::shared_ptr<api::Ipayments_UniqueStarGift>> get_unique_star_gift(
        const std::string& slug);
    awaitable<std::shared_ptr<api::Ipayments_SavedStarGifts>> get_saved_star_gifts(
        const std::string& peer = "me",
        const std::string& offset = "",
        int32_t limit = 50,
        std::optional<int32_t> collection_id = std::nullopt,
        bool exclude_unsaved = false,
        bool exclude_saved = false,
        bool exclude_unlimited = false,
        bool exclude_unique = false,
        bool sort_by_value = false,
        bool exclude_upgradable = false,
        bool exclude_unupgradable = false,
        bool peer_color_available = false,
        bool exclude_hosted = false);
    awaitable<std::shared_ptr<api::Ipayments_SavedStarGifts>> get_saved_star_gift(
        const std::vector<std::shared_ptr<api::IInputSavedStarGift>>& stargifts);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftWithdrawalUrl>> get_star_gift_withdrawal_url(
        std::shared_ptr<api::IInputSavedStarGift> stargift,
        const std::vector<uint8_t>& tmp_password);
    awaitable<bool> toggle_chat_star_gift_notifications(const std::string& peer, bool enabled);
    awaitable<bool> toggle_star_gifts_pinned_to_top(
        const std::string& peer,
        const std::vector<std::shared_ptr<api::IInputSavedStarGift>>& stargifts);
    awaitable<bool> can_purchase_store(std::shared_ptr<api::IInputStorePaymentPurpose> purpose);
    awaitable<std::shared_ptr<api::IUpdates>> update_star_gift_price(
        std::shared_ptr<api::IInputSavedStarGift> stargift,
        std::shared_ptr<api::IStarsAmount> resell_amount);
    awaitable<std::shared_ptr<api::IStarGiftCollection>> create_star_gift_collection(
        const std::string& peer,
        const std::string& title,
        const std::vector<std::shared_ptr<api::IInputSavedStarGift>>& stargifts);
    awaitable<std::shared_ptr<api::IStarGiftCollection>> update_star_gift_collection(
        const std::string& peer,
        int32_t collection_id,
        const std::optional<std::string>& title = std::nullopt,
        const std::optional<std::vector<std::shared_ptr<api::IInputSavedStarGift>>>& delete_stargift =
            std::nullopt,
        const std::optional<std::vector<std::shared_ptr<api::IInputSavedStarGift>>>& add_stargift =
            std::nullopt,
        const std::optional<std::vector<std::shared_ptr<api::IInputSavedStarGift>>>& order =
            std::nullopt);
    awaitable<bool> reorder_star_gift_collections(
        const std::string& peer, const std::vector<int32_t>& order);
    awaitable<bool> delete_star_gift_collection(const std::string& peer, int32_t collection_id);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftCollections>> get_star_gift_collections(
        const std::string& peer = "me", int64_t hash = 0);
    awaitable<std::shared_ptr<api::Ipayments_UniqueStarGiftValueInfo>>
        get_unique_star_gift_value_info(const std::string& slug);
    awaitable<std::shared_ptr<api::Ipayments_CheckCanSendGiftResult>> check_can_send_gift(
        int64_t gift_id);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftAuctionState>> get_star_gift_auction_state(
        std::shared_ptr<api::IInputStarGiftAuction> auction, int32_t version = 0);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftAuctionAcquiredGifts>>
        get_star_gift_auction_acquired_gifts(int64_t gift_id);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftActiveAuctions>>
        get_star_gift_active_auctions(int64_t hash = 0);
    awaitable<std::shared_ptr<api::IUpdates>> resolve_star_gift_offer(
        int32_t offer_msg_id, bool decline = false);
    awaitable<std::shared_ptr<api::IUpdates>> send_star_gift_offer(
        const std::string& peer,
        const std::string& slug,
        std::shared_ptr<api::IStarsAmount> price,
        int32_t duration,
        std::optional<int64_t> allow_paid_stars = std::nullopt);
    awaitable<std::shared_ptr<api::Ipayments_StarGiftUpgradeAttributes>>
        get_star_gift_upgrade_attributes(int64_t gift_id);
    awaitable<std::shared_ptr<api::Ipayments_SavedStarGifts>> get_craft_star_gifts(
        int64_t gift_id, const std::string& offset = "", int32_t limit = 50);
    awaitable<std::shared_ptr<api::IUpdates>> craft_star_gift(
        const std::vector<std::shared_ptr<api::IInputSavedStarGift>>& stargifts);

    // Extended messages: quick replies, fact checks, web previews, games, stickers, TTL & effects
    awaitable<bool> report_peer_spam(const std::string& peer);
    awaitable<std::shared_ptr<api::Imessages_PeerSettings>> get_peer_settings(
        const std::string& peer);
    awaitable<std::shared_ptr<api::Imessages_AffectedMessages>> read_message_contents(
        const std::vector<int32_t>& msg_ids);
    awaitable<std::shared_ptr<api::Imessages_WebPagePreview>> get_web_page_preview(
        const std::string& message, const MessageSendOptions& opts = {});
    awaitable<std::shared_ptr<api::Imessages_WebPage>> get_web_page(
        const std::string& url, int32_t hash = 0);
    awaitable<std::shared_ptr<api::Imessages_StickerSetInstallResult>> install_sticker_set(
        const std::string& short_name, bool archived = false);
    awaitable<bool> uninstall_sticker_set(const std::string& short_name);
    awaitable<std::shared_ptr<api::IUpdates>> start_bot(
        const std::string& bot_peer, const std::string& peer, const std::string& start_param = "");
    awaitable<bool> edit_chat_admin(
        int64_t chat_id, const std::string& user_peer, bool is_admin);
    awaitable<std::shared_ptr<api::Imessages_MessageEditData>> get_message_edit_data(
        const std::string& peer, int32_t msg_id);
    awaitable<std::shared_ptr<api::Imessages_BotCallbackAnswer>> get_bot_callback_answer(
        const std::string& peer,
        int32_t msg_id,
        const std::optional<std::vector<uint8_t>>& data = std::nullopt,
        bool game = false,
        const std::string& password = "");
    awaitable<std::shared_ptr<api::IUpdates>> get_all_drafts();
    awaitable<bool> clear_all_drafts();
    awaitable<std::shared_ptr<api::Imessages_FeaturedStickers>> get_featured_stickers(
        int64_t hash = 0);
    awaitable<std::shared_ptr<api::Imessages_FavedStickers>> get_faved_stickers(int64_t hash = 0);
    awaitable<std::vector<std::shared_ptr<api::IStickerSetCovered>>>
        get_attached_document_stickers(const std::shared_ptr<api::IDocument>& doc);
    awaitable<std::vector<std::shared_ptr<api::IStickerSetCovered>>> get_attached_photo_stickers(
        const std::shared_ptr<api::IPhoto>& photo);
    awaitable<std::shared_ptr<api::IUpdates>> set_game_score(
        const std::string& peer,
        int32_t msg_id,
        const std::string& user_peer,
        int32_t score,
        bool edit_message = false,
        bool force = false);
    awaitable<std::shared_ptr<api::Imessages_HighScores>> get_game_high_scores(
        const std::string& peer, int32_t msg_id, const std::string& user_peer);
    awaitable<bool> set_bot_shipping_results(
        int64_t query_id,
        const std::optional<std::vector<std::shared_ptr<api::IShippingOption>>>& shipping_options =
            std::nullopt,
        const std::optional<std::string>& error = std::nullopt);
    awaitable<bool> set_bot_precheckout_results(
        int64_t query_id, bool success = true, const std::optional<std::string>& error = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> send_screenshot_notification(
        const std::string& peer, int32_t reply_to_msg_id);
    awaitable<std::shared_ptr<api::IChatOnlines>> get_chat_onlines(const std::string& peer);
    awaitable<std::shared_ptr<api::Imessages_Messages>> get_scheduled_messages(
        const std::string& peer, const std::vector<int32_t>& msg_ids);
    awaitable<std::shared_ptr<api::Imessages_VotesList>> get_poll_votes(
        const std::string& peer,
        int32_t msg_id,
        const std::optional<std::vector<uint8_t>>& option = std::nullopt,
        const std::optional<std::string>& offset = std::nullopt,
        int32_t limit = 50);
    awaitable<std::shared_ptr<api::Imessages_AvailableReactions>> get_available_reactions(
        int32_t hash = 0);
    awaitable<bool> set_default_reaction(std::shared_ptr<api::IReaction> reaction);
    awaitable<bool> rate_transcribed_audio(
        const std::string& peer, int32_t msg_id, int64_t transcription_id, bool good);
    awaitable<std::shared_ptr<api::Imessages_AllStickers>> get_emoji_stickers(int64_t hash = 0);
    awaitable<std::shared_ptr<api::IEmojiList>> search_custom_emoji(
        const std::string& emoticon, int64_t hash = 0);
    awaitable<bool> set_default_history_ttl(int32_t period_seconds);
    awaitable<std::shared_ptr<api::IDefaultHistoryTTL>> get_default_history_ttl();
    awaitable<bool> toggle_peer_translations(const std::string& peer, bool disabled);
    awaitable<std::shared_ptr<api::IOutboxReadDate>> get_outbox_read_date(
        const std::string& peer, int32_t msg_id);
    awaitable<std::shared_ptr<api::Imessages_QuickReplies>> get_quick_replies(int64_t hash = 0);
    awaitable<bool> check_quick_reply_shortcut(const std::string& shortcut);
    awaitable<bool> edit_quick_reply_shortcut(int32_t shortcut_id, const std::string& shortcut);
    awaitable<bool> delete_quick_reply_shortcut(int32_t shortcut_id);
    awaitable<std::shared_ptr<api::IUpdates>> send_quick_reply_messages(
        const std::string& peer, int32_t shortcut_id, const std::vector<int32_t>& msg_ids);
    awaitable<std::shared_ptr<api::IUpdates>> delete_quick_reply_messages(
        int32_t shortcut_id, const std::vector<int32_t>& msg_ids);
    awaitable<std::shared_ptr<api::Imessages_AvailableEffects>> get_available_effects(
        int32_t hash = 0);
    awaitable<std::shared_ptr<api::IUpdates>> edit_fact_check(
        const std::string& peer, int32_t msg_id, const std::string& text_html);
    awaitable<std::shared_ptr<api::IUpdates>> delete_fact_check(
        const std::string& peer, int32_t msg_id);

    // Finalize auth (100%): Firebase Phone Number Verification (PNV)
    awaitable<std::shared_ptr<api::Iauth_FirebasePnvIntent>> init_firebase_pnv_login(
        int32_t api_id,
        const std::string& api_hash,
        const std::optional<std::vector<int64_t>>& except_ids = std::nullopt);
    awaitable<std::shared_ptr<api::Iauth_Authorization>> finish_firebase_pnv_login(
        const std::string& google_token);
    awaitable<std::shared_ptr<api::Iauth_Authorization>> firebase_pnv_sign_up(
        const std::string& first_name,
        const std::string& last_name = "",
        bool no_joined_notifications = false);

    // Finalize messages (100%): dialogs, E2E secret chats, history import, webviews, AI compose,
    // paid reactions, todos, rich messages, polls, sponsored & saved dialogs
    awaitable<std::vector<std::shared_ptr<api::IReceivedNotifyMessage>>> received_messages(
        int32_t max_id);
    awaitable<std::shared_ptr<api::Imessages_Chats>> get_chats_by_ids(
        const std::vector<int64_t>& chat_ids);
    awaitable<std::shared_ptr<api::Imessages_InvitedUsers>> add_basic_chat_user(
        int64_t chat_id, const std::string& user_peer, int32_t fwd_limit = 50);
    awaitable<std::shared_ptr<api::Imessages_DhConfig>> get_dh_config(
        int32_t version = 0, int32_t random_length = 256);
    awaitable<std::shared_ptr<api::IEncryptedChat>> request_encryption(
        const std::string& user_peer, int32_t random_id, const std::vector<uint8_t>& g_a);
    awaitable<std::shared_ptr<api::IEncryptedChat>> accept_encryption(
        int32_t chat_id,
        int64_t access_hash,
        const std::vector<uint8_t>& g_b,
        int64_t key_fingerprint);
    awaitable<bool> discard_encryption(int32_t chat_id, bool delete_history = false);
    awaitable<bool> set_encrypted_typing(int32_t chat_id, int64_t access_hash, bool typing = true);
    awaitable<bool> read_encrypted_history(int32_t chat_id, int64_t access_hash, int32_t max_date);
    awaitable<std::shared_ptr<api::Imessages_SentEncryptedMessage>> send_encrypted_message(
        int32_t chat_id, int64_t access_hash, const std::vector<uint8_t>& data, bool silent = false);
    awaitable<std::shared_ptr<api::Imessages_SentEncryptedMessage>> send_encrypted_file(
        int32_t chat_id,
        int64_t access_hash,
        const std::vector<uint8_t>& data,
        std::shared_ptr<api::IInputEncryptedFile> file,
        bool silent = false);
    awaitable<std::shared_ptr<api::Imessages_SentEncryptedMessage>> send_encrypted_service(
        int32_t chat_id, int64_t access_hash, const std::vector<uint8_t>& data);
    awaitable<std::vector<int64_t>> received_queue(int32_t max_qts);
    awaitable<bool> report_encrypted_spam(int32_t chat_id, int64_t access_hash);
    awaitable<std::shared_ptr<api::Imessages_Stickers>> get_stickers_by_emoticon(
        const std::string& emoticon, int64_t hash = 0);
    awaitable<bool> reorder_sticker_sets(
        const std::vector<int64_t>& order, bool masks = false, bool emojis = false);
    awaitable<std::shared_ptr<api::IDocument>> get_document_by_hash(
        const std::vector<uint8_t>& sha256, int64_t size, const std::string& mime_type);
    awaitable<std::shared_ptr<api::Imessages_PeerDialogs>> get_peer_dialogs(
        const std::vector<std::string>& peers);
    awaitable<bool> read_featured_stickers(const std::vector<int64_t>& ids);
    awaitable<bool> save_recent_sticker(
        const std::shared_ptr<api::IDocument>& sticker, bool unsave = false, bool attached = false);
    awaitable<bool> clear_recent_stickers(bool attached = false);
    awaitable<std::shared_ptr<api::Imessages_ArchivedStickers>> get_archived_stickers(
        int64_t offset_id = 0, int32_t limit = 50, bool masks = false, bool emojis = false);
    awaitable<std::shared_ptr<api::Imessages_AllStickers>> get_mask_stickers(int64_t hash = 0);
    awaitable<bool> set_inline_game_score(
        std::shared_ptr<api::IInputBotInlineMessageID> id,
        const std::string& user_peer,
        int32_t score,
        bool edit_message = false,
        bool force = false);
    awaitable<std::shared_ptr<api::Imessages_HighScores>> get_inline_game_high_scores(
        std::shared_ptr<api::IInputBotInlineMessageID> id, const std::string& user_peer);
    awaitable<bool> reorder_pinned_dialogs(
        const std::vector<std::string>& order_peers, int32_t folder_id = 0, bool force = false);
    awaitable<std::shared_ptr<api::IMessageMedia>> upload_media(
        const std::string& peer,
        std::shared_ptr<api::IInputMedia> media,
        const std::optional<std::string>& business_connection_id = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_Messages>> get_recent_locations(
        const std::string& peer, int32_t limit = 50, int64_t hash = 0);
    awaitable<std::shared_ptr<api::IEncryptedFile>> upload_encrypted_file(
        int32_t chat_id, int64_t access_hash, std::shared_ptr<api::IInputEncryptedFile> file);
    awaitable<std::shared_ptr<api::Imessages_FoundStickerSets>> search_sticker_sets(
        const std::string& query, int64_t hash = 0, bool exclude_featured = false);
    awaitable<std::vector<std::shared_ptr<api::IMessageRange>>> get_split_ranges();
    awaitable<bool> mark_dialog_unread(
        const std::string& peer,
        bool unread = true,
        const std::optional<std::string>& parent_peer = std::nullopt);
    awaitable<std::vector<std::shared_ptr<api::IDialogPeer>>> get_dialog_unread_marks(
        const std::optional<std::string>& parent_peer = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> get_poll_results(
        const std::string& peer, int32_t msg_id, int64_t poll_hash = 0);
    awaitable<std::shared_ptr<api::IEmojiKeywordsDifference>> get_emoji_keywords(
        const std::string& lang_code);
    awaitable<std::shared_ptr<api::IEmojiKeywordsDifference>> get_emoji_keywords_difference(
        const std::string& lang_code, int32_t from_version);
    awaitable<std::vector<std::shared_ptr<api::IEmojiLanguage>>> get_emoji_keywords_languages(
        const std::vector<std::string>& lang_codes);
    awaitable<std::shared_ptr<api::IEmojiURL>> get_emoji_url(const std::string& lang_code);
    awaitable<std::vector<std::shared_ptr<api::Imessages_SearchCounter>>> get_search_counters(
        const std::string& peer,
        const std::vector<std::shared_ptr<api::IMessagesFilter>>& filters,
        const std::optional<std::string>& saved_peer = std::nullopt,
        std::optional<int32_t> top_msg_id = std::nullopt);
    awaitable<std::shared_ptr<api::IUrlAuthResult>> request_url_auth(
        const std::optional<std::string>& peer = std::nullopt,
        std::optional<int32_t> msg_id = std::nullopt,
        std::optional<int32_t> button_id = std::nullopt,
        const std::optional<std::string>& url = std::nullopt,
        const std::optional<std::string>& in_app_origin = std::nullopt);
    awaitable<std::shared_ptr<api::IUrlAuthResult>> accept_url_auth(
        bool write_allowed = false,
        bool share_phone_number = false,
        const std::optional<std::string>& peer = std::nullopt,
        std::optional<int32_t> msg_id = std::nullopt,
        std::optional<int32_t> button_id = std::nullopt,
        const std::optional<std::string>& url = std::nullopt,
        const std::optional<std::string>& match_code = std::nullopt,
        std::shared_ptr<api::IInputTonConnectOauthSession> tonconnect_session = nullptr);
    awaitable<bool> toggle_sticker_sets(
        const std::vector<std::string>& short_names,
        bool uninstall = false,
        bool archive = false,
        bool unarchive = false);
    awaitable<std::vector<std::shared_ptr<api::IDialogFilterSuggested>>>
        get_suggested_dialog_filters();
    awaitable<std::shared_ptr<api::Imessages_FeaturedStickers>> get_old_featured_stickers(
        int32_t offset = 0, int32_t limit = 50, int64_t hash = 0);
    awaitable<bool> read_discussion(const std::string& peer, int32_t msg_id, int32_t read_max_id);
    awaitable<std::shared_ptr<api::Imessages_AffectedFoundMessages>> delete_phone_call_history(
        bool revoke = false);
    awaitable<std::shared_ptr<api::Imessages_HistoryImportParsed>> check_history_import(
        const std::string& import_head);
    awaitable<std::shared_ptr<api::Imessages_HistoryImport>> init_history_import(
        const std::string& peer, const std::string& file_path, int32_t media_count);
    awaitable<std::shared_ptr<api::IMessageMedia>> upload_imported_media(
        const std::string& peer,
        int64_t import_id,
        const std::string& file_name,
        std::shared_ptr<api::IInputMedia> media);
    awaitable<bool> start_history_import(const std::string& peer, int64_t import_id);
    awaitable<bool> delete_revoked_exported_chat_invites(
        const std::string& peer, const std::string& admin_peer);
    awaitable<bool> delete_exported_chat_invite(
        const std::string& peer, const std::string& link);
    awaitable<std::shared_ptr<api::Imessages_ChatAdminsWithInvites>> get_admins_with_invites(
        const std::string& peer);
    awaitable<std::shared_ptr<api::Imessages_CheckedHistoryImportPeer>> check_history_import_peer(
        const std::string& peer);
    awaitable<std::shared_ptr<api::IUpdates>> set_chat_theme(
        const std::string& peer, std::shared_ptr<api::IInputChatTheme> theme);
    awaitable<std::shared_ptr<api::Imessages_SearchResultsCalendar>> get_search_results_calendar(
        const std::string& peer,
        std::shared_ptr<api::IMessagesFilter> filter,
        int32_t offset_id = 0,
        int32_t offset_date = 0,
        const std::optional<std::string>& saved_peer = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_SearchResultsPositions>>
        get_search_results_positions(
            const std::string& peer,
            std::shared_ptr<api::IMessagesFilter> filter,
            int32_t offset_id = 0,
            int32_t limit = 50,
            const std::optional<std::string>& saved_peer = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> hide_all_chat_join_requests(
        const std::string& peer,
        bool approved = false,
        const std::optional<std::string>& link = std::nullopt);
    awaitable<bool> save_default_send_as(
        const std::string& peer, const std::string& send_as_peer);
    awaitable<std::shared_ptr<api::IUpdates>> get_messages_reactions(
        const std::string& peer, const std::vector<int32_t>& msg_ids);
    awaitable<std::shared_ptr<api::Imessages_Messages>> get_unread_reactions(
        const std::string& peer,
        int32_t offset_id = 0,
        int32_t add_offset = 0,
        int32_t limit = 50,
        int32_t max_id = 0,
        int32_t min_id = 0,
        std::optional<int32_t> top_msg_id = std::nullopt,
        const std::optional<std::string>& saved_peer = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_Messages>> search_sent_media(
        const std::string& query, std::shared_ptr<api::IMessagesFilter> filter, int32_t limit = 50);
    awaitable<std::shared_ptr<api::IAttachMenuBots>> get_attach_menu_bots(int64_t hash = 0);
    awaitable<std::shared_ptr<api::IAttachMenuBotsBot>> get_attach_menu_bot(
        const std::string& bot_peer);
    awaitable<bool> toggle_bot_in_attach_menu(
        const std::string& bot_peer, bool enabled, bool write_allowed = false);
    awaitable<std::shared_ptr<api::IWebViewResult>> request_web_view(
        const std::string& peer,
        const std::string& bot_peer,
        const std::string& platform = "tdesktop",
        const std::optional<std::string>& url = std::nullopt,
        const std::optional<std::string>& start_param = std::nullopt,
        const std::optional<std::string>& theme_params_json = std::nullopt,
        bool from_bot_menu = false,
        bool silent = false,
        bool compact = false,
        bool fullscreen = false,
        std::shared_ptr<api::IInputReplyTo> reply_to = nullptr,
        const std::optional<std::string>& send_as_peer = std::nullopt);
    awaitable<bool> prolong_web_view(
        const std::string& peer,
        const std::string& bot_peer,
        int64_t query_id,
        bool silent = false,
        std::shared_ptr<api::IInputReplyTo> reply_to = nullptr,
        const std::optional<std::string>& send_as_peer = std::nullopt);
    awaitable<std::shared_ptr<api::IWebViewResult>> request_simple_web_view(
        const std::string& bot_peer,
        const std::string& platform = "tdesktop",
        const std::optional<std::string>& url = std::nullopt,
        const std::optional<std::string>& start_param = std::nullopt,
        const std::optional<std::string>& theme_params_json = std::nullopt,
        bool from_switch_webview = false,
        bool from_side_menu = false,
        bool compact = false,
        bool fullscreen = false);
    awaitable<std::shared_ptr<api::IWebViewMessageSent>> send_web_view_result_message(
        const std::string& bot_query_id, std::shared_ptr<api::IInputBotInlineResult> result);
    awaitable<std::shared_ptr<api::IUpdates>> send_web_view_data(
        const std::string& bot_peer, const std::string& button_text, const std::string& data);
    awaitable<std::shared_ptr<api::Imessages_FeaturedStickers>> get_featured_emoji_stickers(
        int64_t hash = 0);
    awaitable<bool> report_reaction(
        const std::string& peer, int32_t msg_id, const std::string& reaction_peer);
    awaitable<std::shared_ptr<api::Imessages_Reactions>> get_top_reactions(
        int32_t limit = 50, int64_t hash = 0);
    awaitable<std::shared_ptr<api::Imessages_Reactions>> get_recent_reactions(
        int32_t limit = 50, int64_t hash = 0);
    awaitable<bool> clear_recent_reactions();
    awaitable<std::shared_ptr<api::IUpdates>> get_extended_media(
        const std::string& peer, const std::vector<int32_t>& msg_ids);
    awaitable<std::shared_ptr<api::IUpdates>> send_bot_requested_peer(
        const std::string& peer,
        int32_t button_id,
        const std::vector<std::string>& requested_peers,
        std::optional<int32_t> msg_id = std::nullopt,
        const std::optional<std::string>& webapp_req_id = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_EmojiGroups>> get_emoji_groups(int32_t hash = 0);
    awaitable<std::shared_ptr<api::Imessages_EmojiGroups>> get_emoji_status_groups(
        int32_t hash = 0);
    awaitable<std::shared_ptr<api::Imessages_EmojiGroups>> get_emoji_profile_photo_groups(
        int32_t hash = 0);
    awaitable<std::shared_ptr<api::Imessages_BotApp>> get_bot_app(
        std::shared_ptr<api::IInputBotApp> app, int64_t hash = 0);
    awaitable<std::shared_ptr<api::IWebViewResult>> request_app_web_view(
        const std::string& peer,
        std::shared_ptr<api::IInputBotApp> app,
        const std::string& platform = "tdesktop",
        const std::optional<std::string>& start_param = std::nullopt,
        const std::optional<std::string>& theme_params_json = std::nullopt,
        bool write_allowed = false,
        bool compact = false,
        bool fullscreen = false);
    awaitable<std::shared_ptr<api::IUpdates>> set_chat_wall_paper(
        const std::string& peer,
        std::shared_ptr<api::IInputWallPaper> wallpaper = nullptr,
        std::shared_ptr<api::IWallPaperSettings> settings = nullptr,
        std::optional<int32_t> msg_id = std::nullopt,
        bool for_both = false,
        bool revert = false);
    awaitable<std::shared_ptr<api::Imessages_FoundStickerSets>> search_emoji_sticker_sets(
        const std::string& query, int64_t hash = 0, bool exclude_featured = false);
    awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> delete_saved_history(
        const std::string& peer,
        int32_t max_id = 0,
        const std::optional<std::string>& parent_peer = std::nullopt,
        std::optional<int32_t> min_date = std::nullopt,
        std::optional<int32_t> max_date = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_SavedDialogs>> get_pinned_saved_dialogs();
    awaitable<bool> toggle_saved_dialog_pin(const std::string& peer, bool pinned = true);
    awaitable<bool> reorder_pinned_saved_dialogs(
        const std::vector<std::string>& order_peers, bool force = false);
    awaitable<std::shared_ptr<api::Imessages_SavedReactionTags>> get_saved_reaction_tags(
        const std::optional<std::string>& peer = std::nullopt, int64_t hash = 0);
    awaitable<bool> update_saved_reaction_tag(
        std::shared_ptr<api::IReaction> reaction,
        const std::optional<std::string>& title = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_Reactions>> get_default_tag_reactions(
        int64_t hash = 0);
    awaitable<bool> reorder_quick_replies(const std::vector<int32_t>& order);
    awaitable<std::shared_ptr<api::Imessages_Messages>> get_quick_reply_messages(
        int32_t shortcut_id,
        const std::optional<std::vector<int32_t>>& msg_ids = std::nullopt,
        int64_t hash = 0);
    awaitable<bool> toggle_dialog_filter_tags(bool enabled);
    awaitable<std::shared_ptr<api::Imessages_MyStickers>> get_my_stickers(
        int64_t offset_id = 0, int32_t limit = 50);
    awaitable<std::shared_ptr<api::Imessages_EmojiGroups>> get_emoji_sticker_groups(
        int32_t hash = 0);
    awaitable<std::vector<std::shared_ptr<api::IFactCheck>>> get_fact_check(
        const std::string& peer, const std::vector<int32_t>& msg_ids);
    awaitable<std::shared_ptr<api::IWebViewResult>> request_main_web_view(
        const std::string& peer,
        const std::string& bot_peer,
        const std::string& platform = "tdesktop",
        const std::optional<std::string>& start_param = std::nullopt,
        const std::optional<std::string>& theme_params_json = std::nullopt,
        bool compact = false,
        bool fullscreen = false);
    awaitable<std::shared_ptr<api::IUpdates>> send_paid_reaction(
        const std::string& peer,
        int32_t msg_id,
        int32_t count,
        std::shared_ptr<api::IPaidReactionPrivacy> privacy = nullptr);
    awaitable<bool> toggle_paid_reaction_privacy(
        const std::string& peer, int32_t msg_id, std::shared_ptr<api::IPaidReactionPrivacy> privacy);
    awaitable<std::shared_ptr<api::IUpdates>> get_paid_reaction_privacy();
    awaitable<bool> view_sponsored_message(const std::vector<uint8_t>& random_id);
    awaitable<bool> click_sponsored_message(
        const std::vector<uint8_t>& random_id, bool media = false, bool fullscreen = false);
    awaitable<std::shared_ptr<api::Ichannels_SponsoredMessageReportResult>>
        report_sponsored_message(
            const std::vector<uint8_t>& random_id, const std::vector<uint8_t>& option);
    awaitable<std::shared_ptr<api::Imessages_SponsoredMessages>> get_sponsored_messages(
        const std::string& peer, std::optional<int32_t> msg_id = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_BotPreparedInlineMessage>>
        save_prepared_inline_message(
            std::shared_ptr<api::IInputBotInlineResult> result,
            const std::string& user_peer,
            const std::optional<std::vector<std::shared_ptr<api::IInlineQueryPeerType>>>&
                peer_types = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_PreparedInlineMessage>> get_prepared_inline_message(
        const std::string& bot_peer, const std::string& id);
    awaitable<std::shared_ptr<api::Imessages_FoundStickers>> search_stickers(
        const std::string& query,
        const std::string& emoticon = "",
        const std::vector<std::string>& lang_code = {"en"},
        int32_t offset = 0,
        int32_t limit = 50,
        int64_t hash = 0,
        bool emojis = false);
    awaitable<bool> report_messages_delivery(
        const std::string& peer, const std::vector<int32_t>& msg_ids, bool push = true);
    awaitable<std::shared_ptr<api::Imessages_SavedDialogs>> get_saved_dialogs_by_id(
        const std::vector<std::string>& peers,
        const std::optional<std::string>& parent_peer = std::nullopt);
    awaitable<bool> read_saved_history(
        const std::string& parent_peer, const std::string& peer, int32_t max_id = 0);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_todo_completed(
        const std::string& peer,
        int32_t msg_id,
        const std::vector<int32_t>& completed,
        const std::vector<int32_t>& incompleted = {});
    awaitable<std::shared_ptr<api::IUpdates>> append_todo_list(
        const std::string& peer,
        int32_t msg_id,
        const std::vector<std::shared_ptr<api::ITodoItem>>& list);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_suggested_post_approval(
        const std::string& peer,
        int32_t msg_id,
        bool reject = false,
        std::optional<int32_t> schedule_date = std::nullopt,
        const std::optional<std::string>& reject_comment = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_ForumTopics>> get_forum_topics_by_id(
        const std::string& peer, const std::vector<int32_t>& topic_ids);
    awaitable<std::shared_ptr<api::IUpdates>> reorder_pinned_forum_topics(
        const std::string& peer, const std::vector<int32_t>& order, bool force = false);
    awaitable<std::shared_ptr<api::Imessages_EmojiGameInfo>> get_emoji_game_info();
    awaitable<std::shared_ptr<api::ITextWithEntities>> summarize_text(
        const std::string& peer,
        int32_t msg_id,
        const std::optional<std::string>& to_lang = std::nullopt,
        const std::optional<std::string>& tone = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> edit_chat_creator(
        const std::string& peer, const std::string& user_peer, const std::string& password);
    awaitable<std::shared_ptr<api::IUser>> get_future_chat_creator_after_leave(
        const std::string& peer);
    awaitable<std::shared_ptr<api::IUpdates>> edit_chat_participant_rank(
        const std::string& peer, const std::string& participant_peer, const std::string& rank);
    awaitable<bool> decline_url_auth(const std::string& url);
    awaitable<bool> check_url_auth_match_code(
        const std::string& url, const std::string& match_code);
    awaitable<std::shared_ptr<api::Imessages_ComposedMessageWithAI>> compose_message_with_ai(
        const std::string& html_text,
        bool proofread = false,
        bool emojify = false,
        const std::optional<std::string>& translate_to_lang = std::nullopt,
        std::shared_ptr<api::IInputAiComposeTone> tone = nullptr);
    awaitable<bool> report_read_metrics(
        const std::string& peer,
        const std::vector<std::shared_ptr<api::IInputMessageReadMetric>>& metrics);
    awaitable<bool> report_music_listen(
        const std::shared_ptr<api::IDocument>& doc, int32_t listened_duration);
    awaitable<std::shared_ptr<api::IUpdates>> add_poll_answer(
        const std::string& peer, int32_t msg_id, std::shared_ptr<api::IPollAnswer> answer);
    awaitable<std::shared_ptr<api::IUpdates>> delete_poll_answer(
        const std::string& peer, int32_t msg_id, const std::vector<uint8_t>& option);
    awaitable<std::shared_ptr<api::Imessages_Messages>> get_unread_poll_votes(
        const std::string& peer,
        int32_t offset_id = 0,
        int32_t add_offset = 0,
        int32_t limit = 50,
        int32_t max_id = 0,
        int32_t min_id = 0,
        std::optional<int32_t> top_msg_id = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> read_poll_votes(
        const std::string& peer, std::optional<int32_t> top_msg_id = std::nullopt);
    awaitable<std::shared_ptr<api::IInputBotInlineMessageID>> set_bot_guest_chat_result(
        int64_t query_id, std::shared_ptr<api::IInputBotInlineResult> result);
    awaitable<bool> delete_participant_reactions(
        const std::string& peer, const std::string& participant_peer);
    awaitable<std::shared_ptr<api::IUpdates>> delete_participant_reaction(
        const std::string& peer, int32_t msg_id, const std::string& participant_peer);
    awaitable<std::shared_ptr<api::Imessages_Messages>> get_personal_channel_history(
        const std::string& user_peer,
        int32_t limit = 50,
        int32_t max_id = 0,
        int32_t min_id = 0,
        int64_t hash = 0);
    awaitable<std::shared_ptr<api::Imessages_Messages>> get_rich_message(
        const std::string& peer, int32_t msg_id);
    awaitable<std::shared_ptr<api::Imessages_TranslatedRichMessage>> translate_rich_message(
        const std::string& to_lang,
        const std::optional<std::string>& peer = std::nullopt,
        const std::optional<std::vector<int32_t>>& msg_ids = std::nullopt,
        const std::optional<std::vector<std::shared_ptr<api::IInputRichMessage>>>& text =
            std::nullopt,
        const std::optional<std::string>& tone = std::nullopt);
    awaitable<std::shared_ptr<api::Imessages_ComposedRichMessageWithAI>>
        compose_rich_message_with_ai(
            std::shared_ptr<api::IInputRichMessage> text = nullptr,
            bool proofread = false,
            bool emojify = false,
            const std::optional<std::string>& translate_to_lang = std::nullopt,
            std::shared_ptr<api::IInputAiComposeTone> tone = nullptr);
    awaitable<std::shared_ptr<api::IWebViewResult>> request_chat_join_web_view(
        int64_t query_id,
        const std::string& platform = "tdesktop",
        const std::optional<std::string>& theme_params_json = std::nullopt);
    awaitable<bool> report_feed_events(
        const std::vector<std::shared_ptr<api::IInputFeedEvent>>& events);

    // Root MTProto invocation wrappers (100% root coverage)
    awaitable<std::shared_ptr<api::ITLObject>> invoke_after_msg(
        int64_t msg_id, std::shared_ptr<api::ITLObject> query);
    awaitable<std::shared_ptr<api::ITLObject>> invoke_after_msgs(
        const std::vector<int64_t>& msg_ids, std::shared_ptr<api::ITLObject> query);
    awaitable<std::shared_ptr<api::ITLObject>> invoke_without_updates(
        std::shared_ptr<api::ITLObject> query);
    awaitable<std::shared_ptr<api::ITLObject>> invoke_with_messages_range(
        int32_t min_id, int32_t max_id, std::shared_ptr<api::ITLObject> query);
    awaitable<std::shared_ptr<api::ITLObject>> invoke_with_takeout(
        int64_t takeout_id, std::shared_ptr<api::ITLObject> query);
    awaitable<std::shared_ptr<api::ITLObject>> invoke_with_business_connection(
        const std::string& connection_id, std::shared_ptr<api::ITLObject> query);
    awaitable<std::shared_ptr<api::ITLObject>> invoke_with_google_play_integrity(
        const std::string& nonce,
        const std::string& token,
        std::shared_ptr<api::ITLObject> query);
    awaitable<std::shared_ptr<api::ITLObject>> invoke_with_apns_secret(
        const std::string& nonce,
        const std::string& secret,
        std::shared_ptr<api::ITLObject> query);
    awaitable<std::shared_ptr<api::ITLObject>> invoke_with_recaptcha(
        const std::string& token, std::shared_ptr<api::ITLObject> query);

    // Low-level chunked upload & CDN file retrieval (100% upload coverage)
    awaitable<bool> save_file_part(
        int64_t file_id, int32_t file_part, const std::vector<uint8_t>& bytes);
    awaitable<std::shared_ptr<api::Iupload_File>> get_file_chunk(
        std::shared_ptr<api::IInputFileLocation> location,
        int64_t offset,
        int32_t limit,
        bool precise = false,
        bool cdn_supported = true);
    awaitable<bool> save_big_file_part(
        int64_t file_id,
        int32_t file_part,
        int32_t file_total_parts,
        const std::vector<uint8_t>& bytes);
    awaitable<std::shared_ptr<api::Iupload_WebFile>> get_web_file(
        std::shared_ptr<api::IInputWebFileLocation> location, int32_t offset, int32_t limit);
    awaitable<std::shared_ptr<api::Iupload_CdnFile>> get_cdn_file(
        const std::vector<uint8_t>& file_token, int64_t offset, int32_t limit);
    awaitable<std::vector<std::shared_ptr<api::IFileHash>>> reupload_cdn_file(
        const std::vector<uint8_t>& file_token, const std::vector<uint8_t>& request_token);
    awaitable<std::vector<std::shared_ptr<api::IFileHash>>> get_cdn_file_hashes(
        const std::vector<uint8_t>& file_token, int64_t offset);
    awaitable<std::vector<std::shared_ptr<api::IFileHash>>> get_file_hashes(
        std::shared_ptr<api::IInputFileLocation> location, int64_t offset);

    // Calls, group calls, live streams & conference calls (100% phone coverage)
    awaitable<std::shared_ptr<api::IDataJSON>> get_call_config();
    awaitable<std::shared_ptr<api::Iphone_PhoneCall>> request_call(
        const std::string& user_peer,
        int32_t random_id,
        const std::vector<uint8_t>& g_a_hash,
        std::shared_ptr<api::IPhoneCallProtocol> protocol,
        bool video = false);
    awaitable<std::shared_ptr<api::Iphone_PhoneCall>> accept_call(
        int64_t call_id,
        int64_t access_hash,
        const std::vector<uint8_t>& g_b,
        std::shared_ptr<api::IPhoneCallProtocol> protocol);
    awaitable<std::shared_ptr<api::Iphone_PhoneCall>> confirm_call(
        int64_t call_id,
        int64_t access_hash,
        const std::vector<uint8_t>& g_a,
        int64_t key_fingerprint,
        std::shared_ptr<api::IPhoneCallProtocol> protocol);
    awaitable<bool> received_call(int64_t call_id, int64_t access_hash);
    awaitable<std::shared_ptr<api::IUpdates>> discard_call(
        int64_t call_id,
        int64_t access_hash,
        int32_t duration,
        std::shared_ptr<api::IPhoneCallDiscardReason> reason,
        int64_t connection_id,
        bool video = false);
    awaitable<std::shared_ptr<api::IUpdates>> set_call_rating(
        int64_t call_id,
        int64_t access_hash,
        int32_t rating,
        const std::string& comment = "",
        bool user_initiative = true);
    awaitable<bool> save_call_debug(
        int64_t call_id, int64_t access_hash, const std::string& debug_json);
    awaitable<bool> send_call_signaling_data(
        int64_t call_id, int64_t access_hash, const std::vector<uint8_t>& data);
    awaitable<std::shared_ptr<api::IUpdates>> create_group_call(
        const std::string& peer,
        const std::optional<std::string>& title = std::nullopt,
        std::optional<int32_t> schedule_date = std::nullopt,
        bool rtmp_stream = false,
        int32_t random_id = 0);
    awaitable<std::shared_ptr<api::IUpdates>> join_group_call(
        int64_t call_id,
        int64_t access_hash,
        const std::string& join_as_peer,
        const std::string& params_json,
        bool muted = false,
        bool video_stopped = false,
        const std::optional<std::string>& invite_hash = std::nullopt,
        const std::optional<std::array<uint8_t, 32>>& public_key = std::nullopt,
        const std::optional<std::vector<uint8_t>>& block = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> leave_group_call(
        int64_t call_id, int64_t access_hash, int32_t source);
    awaitable<std::shared_ptr<api::IUpdates>> invite_to_group_call(
        int64_t call_id, int64_t access_hash, const std::vector<std::string>& user_peers);
    awaitable<std::shared_ptr<api::IUpdates>> discard_group_call(
        int64_t call_id, int64_t access_hash);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_group_call_settings(
        int64_t call_id,
        int64_t access_hash,
        bool reset_invite_hash = false,
        std::optional<bool> join_muted = std::nullopt,
        std::optional<bool> messages_enabled = std::nullopt,
        std::optional<int64_t> send_paid_messages_stars = std::nullopt);
    awaitable<std::shared_ptr<api::Iphone_GroupCall>> get_group_call(
        int64_t call_id, int64_t access_hash, int32_t limit = 50);
    awaitable<std::shared_ptr<api::Iphone_GroupParticipants>> get_group_call_participants(
        int64_t call_id,
        int64_t access_hash,
        const std::vector<std::string>& participant_peers = {},
        const std::vector<int32_t>& sources = {},
        const std::string& offset = "",
        int32_t limit = 50);
    awaitable<std::vector<int32_t>> check_group_call(
        int64_t call_id, int64_t access_hash, const std::vector<int32_t>& sources);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_group_call_record(
        int64_t call_id,
        int64_t access_hash,
        bool start,
        bool video = false,
        const std::optional<std::string>& title = std::nullopt,
        std::optional<bool> video_portrait = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> edit_group_call_participant(
        int64_t call_id,
        int64_t access_hash,
        const std::string& participant_peer,
        std::optional<bool> muted = std::nullopt,
        std::optional<int32_t> volume = std::nullopt,
        std::optional<bool> raise_hand = std::nullopt,
        std::optional<bool> video_stopped = std::nullopt,
        std::optional<bool> video_paused = std::nullopt,
        std::optional<bool> presentation_paused = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> edit_group_call_title(
        int64_t call_id, int64_t access_hash, const std::string& title);
    awaitable<std::shared_ptr<api::Iphone_JoinAsPeers>> get_group_call_join_as(
        const std::string& peer);
    awaitable<std::shared_ptr<api::Iphone_ExportedGroupCallInvite>> export_group_call_invite(
        int64_t call_id, int64_t access_hash, bool can_self_unmute = false);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_group_call_start_subscription(
        int64_t call_id, int64_t access_hash, bool subscribed);
    awaitable<std::shared_ptr<api::IUpdates>> start_scheduled_group_call(
        int64_t call_id, int64_t access_hash);
    awaitable<bool> save_default_group_call_join_as(
        const std::string& peer, const std::string& join_as_peer);
    awaitable<std::shared_ptr<api::IUpdates>> join_group_call_presentation(
        int64_t call_id, int64_t access_hash, const std::string& params_json);
    awaitable<std::shared_ptr<api::IUpdates>> leave_group_call_presentation(
        int64_t call_id, int64_t access_hash);
    awaitable<std::shared_ptr<api::Iphone_GroupCallStreamChannels>> get_group_call_stream_channels(
        int64_t call_id, int64_t access_hash);
    awaitable<std::shared_ptr<api::Iphone_GroupCallStreamRtmpUrl>> get_group_call_stream_rtmp_url(
        const std::string& peer, bool revoke = false, bool live_story = false);
    awaitable<bool> save_call_log(
        int64_t call_id, int64_t access_hash, const std::string& file_path);
    awaitable<std::shared_ptr<api::IUpdates>> create_conference_call(
        bool muted = false,
        bool video_stopped = false,
        bool join = false,
        int32_t random_id = 0,
        const std::optional<std::array<uint8_t, 32>>& public_key = std::nullopt,
        const std::optional<std::vector<uint8_t>>& block = std::nullopt,
        const std::optional<std::string>& params_json = std::nullopt);
    awaitable<std::shared_ptr<api::IUpdates>> delete_conference_call_participants(
        int64_t call_id,
        int64_t access_hash,
        const std::vector<int64_t>& ids,
        const std::vector<uint8_t>& block,
        bool only_left = false,
        bool kick = false);
    awaitable<std::shared_ptr<api::IUpdates>> send_conference_call_broadcast(
        int64_t call_id, int64_t access_hash, const std::vector<uint8_t>& block);
    awaitable<std::shared_ptr<api::IUpdates>> invite_conference_call_participant(
        int64_t call_id, int64_t access_hash, const std::string& user_peer, bool video = false);
    awaitable<std::shared_ptr<api::IUpdates>> decline_conference_call_invite(int32_t msg_id);
    awaitable<std::shared_ptr<api::IUpdates>> get_group_call_chain_blocks(
        int64_t call_id, int64_t access_hash, int32_t sub_chain_id, int32_t offset, int32_t limit);
    awaitable<std::shared_ptr<api::IUpdates>> send_group_call_message(
        int64_t call_id,
        int64_t access_hash,
        const std::string& message_html,
        std::optional<int64_t> allow_paid_stars = std::nullopt,
        const std::optional<std::string>& send_as_peer = std::nullopt);
    awaitable<bool> send_group_call_encrypted_message(
        int64_t call_id, int64_t access_hash, const std::vector<uint8_t>& encrypted_message);
    awaitable<std::shared_ptr<api::IUpdates>> delete_group_call_messages(
        int64_t call_id,
        int64_t access_hash,
        const std::vector<int32_t>& msg_ids,
        bool report_spam = false);
    awaitable<std::shared_ptr<api::IUpdates>> delete_group_call_participant_messages(
        int64_t call_id,
        int64_t access_hash,
        const std::string& participant_peer,
        bool report_spam = false);
    awaitable<std::shared_ptr<api::Iphone_GroupCallStars>> get_group_call_stars(
        int64_t call_id, int64_t access_hash);
    awaitable<bool> save_group_call_default_send_as(
        int64_t call_id, int64_t access_hash, const std::string& send_as_peer);

    // Extended account: business, themes, wallpapers, ringtones, passkeys, SIM bind,
    // takeout, Passport secure values & settings (100% account coverage -> 913/913 Layer 237)
    awaitable<bool> register_device(
        int32_t token_type,
        const std::string& token,
        bool app_sandbox = false,
        const std::vector<uint8_t>& secret = {},
        const std::vector<int64_t>& other_uids = {},
        bool no_muted = false);
    awaitable<bool> unregister_device(
        int32_t token_type, const std::string& token, const std::vector<int64_t>& other_uids = {});
    awaitable<std::shared_ptr<api::Iaccount_WallPapers>> get_wallpapers(int64_t hash = 0);
    awaitable<bool> report_peer(
        const std::string& peer,
        std::shared_ptr<api::IReportReason> reason,
        const std::string& message = "");
    awaitable<bool> delete_account(
        const std::string& reason, const std::string& password = "");
    awaitable<std::shared_ptr<api::Iauth_SentCode>> send_change_phone_code(
        const std::string& phone_number, std::shared_ptr<api::ICodeSettings> settings = nullptr);
    awaitable<std::shared_ptr<api::IUser>> change_phone(
        const std::string& phone_number,
        const std::string& phone_code_hash,
        const std::string& phone_code);
    awaitable<bool> update_device_locked(int32_t period_seconds);
    awaitable<bool> reset_authorization(int64_t hash);
    awaitable<std::shared_ptr<api::Iaccount_PasswordSettings>> get_password_settings(
        const std::string& password);
    awaitable<bool> update_password_settings(
        const std::string& password,
        std::shared_ptr<api::Iaccount_PasswordInputSettings> new_settings);
    awaitable<std::shared_ptr<api::Iauth_SentCode>> send_confirm_phone_code(
        const std::string& hash, std::shared_ptr<api::ICodeSettings> settings = nullptr);
    awaitable<bool> confirm_phone(
        const std::string& phone_code_hash, const std::string& phone_code);
    awaitable<std::shared_ptr<api::Iaccount_TmpPassword>> get_tmp_password(
        const std::string& password, int32_t period_seconds);
    awaitable<std::shared_ptr<api::Iaccount_WebAuthorizations>> get_web_authorizations();
    awaitable<bool> reset_web_authorization(int64_t hash);
    awaitable<bool> reset_web_authorizations();
    awaitable<std::vector<std::shared_ptr<api::ISecureValue>>> get_all_secure_values();
    awaitable<std::vector<std::shared_ptr<api::ISecureValue>>> get_secure_value(
        const std::vector<std::shared_ptr<api::ISecureValueType>>& types);
    awaitable<std::shared_ptr<api::ISecureValue>> save_secure_value(
        std::shared_ptr<api::IInputSecureValue> value, int64_t secure_secret_id);
    awaitable<bool> delete_secure_value(
        const std::vector<std::shared_ptr<api::ISecureValueType>>& types);
    awaitable<std::shared_ptr<api::Iaccount_AuthorizationForm>> get_authorization_form(
        int64_t bot_id, const std::string& scope, const std::string& public_key);
    awaitable<bool> accept_authorization(
        int64_t bot_id,
        const std::string& scope,
        const std::string& public_key,
        const std::vector<std::shared_ptr<api::ISecureValueHash>>& value_hashes,
        std::shared_ptr<api::ISecureCredentialsEncrypted> credentials);
    awaitable<std::shared_ptr<api::Iauth_SentCode>> send_verify_phone_code(
        const std::string& phone_number, std::shared_ptr<api::ICodeSettings> settings = nullptr);
    awaitable<bool> verify_phone(
        const std::string& phone_number,
        const std::string& phone_code_hash,
        const std::string& phone_code);
    awaitable<std::shared_ptr<api::Iaccount_SentEmailCode>> send_verify_email_code(
        std::shared_ptr<api::IEmailVerifyPurpose> purpose, const std::string& email);
    awaitable<std::shared_ptr<api::Iaccount_EmailVerified>> verify_email(
        std::shared_ptr<api::IEmailVerifyPurpose> purpose,
        std::shared_ptr<api::IEmailVerification> verification);
    awaitable<std::shared_ptr<api::Iaccount_Takeout>> init_takeout_session(
        bool contacts = true,
        bool message_users = true,
        bool message_chats = true,
        bool message_megagroups = true,
        bool message_channels = true,
        bool files = false,
        std::optional<int64_t> file_max_size = std::nullopt);
    awaitable<bool> finish_takeout_session(bool success = true);
    awaitable<bool> confirm_password_email(const std::string& code);
    awaitable<bool> resend_password_email();
    awaitable<bool> cancel_password_email();
    awaitable<bool> get_contact_sign_up_notification();
    awaitable<bool> set_contact_sign_up_notification(bool silent);
    awaitable<std::shared_ptr<api::IUpdates>> get_notify_exceptions(
        bool compare_sound = true,
        bool compare_stories = true,
        std::shared_ptr<api::IInputNotifyPeer> peer = nullptr);
    awaitable<std::shared_ptr<api::IWallPaper>> get_wallpaper(
        std::shared_ptr<api::IInputWallPaper> wallpaper);
    awaitable<std::shared_ptr<api::IWallPaper>> upload_wallpaper(
        const std::string& file_path,
        const std::string& mime_type,
        std::shared_ptr<api::IWallPaperSettings> settings,
        bool for_chat = false);
    awaitable<bool> save_wallpaper(
        std::shared_ptr<api::IInputWallPaper> wallpaper,
        std::shared_ptr<api::IWallPaperSettings> settings,
        bool unsave = false);
    awaitable<bool> install_wallpaper(
        std::shared_ptr<api::IInputWallPaper> wallpaper,
        std::shared_ptr<api::IWallPaperSettings> settings);
    awaitable<bool> reset_wallpapers();
    awaitable<std::shared_ptr<api::Iaccount_AutoDownloadSettings>> get_auto_download_settings();
    awaitable<bool> save_auto_download_settings(
        std::shared_ptr<api::IAutoDownloadSettings> settings,
        bool low = false,
        bool high = false);
    awaitable<std::shared_ptr<api::IDocument>> upload_theme(
        const std::string& file_path,
        const std::string& file_name,
        const std::string& mime_type,
        const std::optional<std::string>& thumb_path = std::nullopt);
    awaitable<std::shared_ptr<api::ITheme>> create_theme(
        const std::string& slug,
        const std::string& title,
        const std::shared_ptr<api::IDocument>& document = nullptr,
        const std::optional<std::vector<std::shared_ptr<api::IInputThemeSettings>>>& settings =
            std::nullopt);
    awaitable<std::shared_ptr<api::ITheme>> update_theme(
        const std::string& format,
        std::shared_ptr<api::IInputTheme> theme,
        const std::optional<std::string>& slug = std::nullopt,
        const std::optional<std::string>& title = std::nullopt,
        const std::shared_ptr<api::IDocument>& document = nullptr,
        const std::optional<std::vector<std::shared_ptr<api::IInputThemeSettings>>>& settings =
            std::nullopt);
    awaitable<bool> save_theme(std::shared_ptr<api::IInputTheme> theme, bool unsave = false);
    awaitable<bool> install_theme(
        bool dark = false,
        std::shared_ptr<api::IInputTheme> theme = nullptr,
        const std::optional<std::string>& format = std::nullopt,
        std::shared_ptr<api::IBaseTheme> base_theme = nullptr);
    awaitable<std::shared_ptr<api::ITheme>> get_theme(
        const std::string& format, std::shared_ptr<api::IInputTheme> theme);
    awaitable<std::shared_ptr<api::Iaccount_Themes>> get_themes(
        const std::string& format, int64_t hash = 0);
    awaitable<bool> set_content_settings(bool sensitive_enabled);
    awaitable<std::shared_ptr<api::Iaccount_ContentSettings>> get_content_settings();
    awaitable<std::vector<std::shared_ptr<api::IWallPaper>>> get_multi_wallpapers(
        const std::vector<std::shared_ptr<api::IInputWallPaper>>& wallpapers);
    awaitable<std::shared_ptr<api::IGlobalPrivacySettings>> get_global_privacy_settings();
    awaitable<bool> report_profile_photo(
        const std::string& peer,
        const std::shared_ptr<api::IPhoto>& photo,
        std::shared_ptr<api::IReportReason> reason,
        const std::string& message = "");
    awaitable<std::shared_ptr<api::Iaccount_ResetPasswordResult>> reset_account_password();
    awaitable<bool> decline_password_reset();
    awaitable<std::shared_ptr<api::Iaccount_Themes>> get_chat_themes(int64_t hash = 0);
    awaitable<bool> set_authorization_ttl(int32_t authorization_ttl_days);
    awaitable<bool> change_authorization_settings(
        int64_t hash,
        bool confirmed = true,
        std::optional<bool> encrypted_requests_disabled = std::nullopt,
        std::optional<bool> call_requests_disabled = std::nullopt);
    awaitable<std::shared_ptr<api::Iaccount_SavedRingtones>> get_saved_ringtones(int64_t hash = 0);
    awaitable<std::shared_ptr<api::Iaccount_SavedRingtone>> save_ringtone(
        const std::shared_ptr<api::IDocument>& doc, bool unsave = false);
    awaitable<std::shared_ptr<api::IDocument>> upload_ringtone(
        const std::string& file_path, const std::string& file_name, const std::string& mime_type);
    awaitable<bool> update_account_emoji_status(std::shared_ptr<api::IEmojiStatus> emoji_status);
    awaitable<std::shared_ptr<api::Iaccount_EmojiStatuses>> get_default_emoji_statuses(
        int64_t hash = 0);
    awaitable<std::shared_ptr<api::Iaccount_EmojiStatuses>> get_recent_emoji_statuses(
        int64_t hash = 0);
    awaitable<bool> clear_recent_emoji_statuses();
    awaitable<bool> reorder_account_usernames(const std::vector<std::string>& order);
    awaitable<bool> toggle_account_username(const std::string& username, bool active);
    awaitable<std::shared_ptr<api::IEmojiList>> get_default_profile_photo_emojis(int64_t hash = 0);
    awaitable<std::shared_ptr<api::IEmojiList>> get_default_group_photo_emojis(int64_t hash = 0);
    awaitable<std::shared_ptr<api::Iaccount_AutoSaveSettings>> get_auto_save_settings();
    awaitable<bool> save_auto_save_settings(
        std::shared_ptr<api::IAutoSaveSettings> settings,
        bool users = false,
        bool chats = false,
        bool broadcasts = false,
        const std::optional<std::string>& peer = std::nullopt);
    awaitable<bool> delete_auto_save_exceptions();
    awaitable<bool> invalidate_sign_in_codes(const std::vector<std::string>& codes);
    awaitable<bool> update_account_color(
        std::shared_ptr<api::IPeerColor> color = nullptr, bool for_profile = false);
    awaitable<std::shared_ptr<api::IEmojiList>> get_default_background_emojis(int64_t hash = 0);
    awaitable<std::shared_ptr<api::Iaccount_EmojiStatuses>> get_channel_default_emoji_statuses(
        int64_t hash = 0);
    awaitable<std::shared_ptr<api::IEmojiList>> get_channel_restricted_status_emojis(
        int64_t hash = 0);
    awaitable<bool> update_business_work_hours(
        std::shared_ptr<api::IBusinessWorkHours> business_work_hours = nullptr);
    awaitable<bool> update_business_location(
        std::optional<double> lat = std::nullopt,
        std::optional<double> lng = std::nullopt,
        std::optional<int32_t> accuracy_radius = std::nullopt,
        const std::optional<std::string>& address = std::nullopt);
    awaitable<bool> update_business_greeting_message(
        std::shared_ptr<api::IInputBusinessGreetingMessage> message = nullptr);
    awaitable<bool> update_business_away_message(
        std::shared_ptr<api::IInputBusinessAwayMessage> message = nullptr);
    awaitable<std::shared_ptr<api::IUpdates>> update_connected_bot(
        const std::string& bot_peer,
        std::shared_ptr<api::IInputBusinessBotRecipients> recipients,
        std::shared_ptr<api::IBusinessBotRights> rights = nullptr,
        bool deleted = false);
    awaitable<std::shared_ptr<api::Iaccount_ConnectedBots>> get_connected_bots();
    awaitable<std::shared_ptr<api::IUpdates>> get_bot_business_connection(
        const std::string& connection_id);
    awaitable<bool> update_business_intro(
        std::shared_ptr<api::IInputBusinessIntro> intro = nullptr);
    awaitable<bool> toggle_connected_bot_paused(const std::string& peer, bool paused);
    awaitable<bool> disable_peer_connected_bot(const std::string& peer);
    awaitable<std::shared_ptr<api::IBusinessChatLink>> create_business_chat_link(
        std::shared_ptr<api::IInputBusinessChatLink> link);
    awaitable<std::shared_ptr<api::IBusinessChatLink>> edit_business_chat_link(
        const std::string& slug, std::shared_ptr<api::IInputBusinessChatLink> link);
    awaitable<bool> delete_business_chat_link(const std::string& slug);
    awaitable<std::shared_ptr<api::Iaccount_BusinessChatLinks>> get_business_chat_links();
    awaitable<std::shared_ptr<api::Iaccount_ResolvedBusinessChatLinks>>
        resolve_business_chat_link(const std::string& slug);
    awaitable<bool> update_personal_channel(const std::string& channel_peer);
    awaitable<bool> toggle_sponsored_messages(bool enabled);
    awaitable<std::shared_ptr<api::IReactionsNotifySettings>> get_reactions_notify_settings();
    awaitable<std::shared_ptr<api::IReactionsNotifySettings>> set_reactions_notify_settings(
        std::shared_ptr<api::IReactionsNotifySettings> settings);
    awaitable<std::shared_ptr<api::Iaccount_EmojiStatuses>> get_collectible_emoji_statuses(
        int64_t hash = 0);
    awaitable<std::shared_ptr<api::Iaccount_PaidMessagesRevenue>> get_paid_messages_revenue(
        const std::string& user_peer, const std::optional<std::string>& parent_peer = std::nullopt);
    awaitable<bool> toggle_no_paid_messages_exception(
        const std::string& user_peer,
        bool refund_charged = false,
        bool require_payment = false,
        const std::optional<std::string>& parent_peer = std::nullopt);
    awaitable<bool> set_account_main_profile_tab(std::shared_ptr<api::IProfileTab> tab);
    awaitable<bool> save_account_music(
        const std::shared_ptr<api::IDocument>& doc,
        bool unsave = false,
        const std::shared_ptr<api::IDocument>& after_doc = nullptr);
    awaitable<std::shared_ptr<api::Iaccount_SavedMusicIds>> get_saved_music_ids(int64_t hash = 0);
    awaitable<std::shared_ptr<api::Iaccount_ChatThemes>> get_unique_gift_chat_themes(
        const std::string& offset = "", int32_t limit = 50, int64_t hash = 0);
    awaitable<std::shared_ptr<api::Iaccount_PasskeyRegistrationOptions>>
        init_passkey_registration();
    awaitable<std::shared_ptr<api::IPasskey>> register_passkey(
        std::shared_ptr<api::IInputPasskeyCredential> credential);
    awaitable<std::shared_ptr<api::Iaccount_Passkeys>> get_passkeys();
    awaitable<bool> delete_passkey(const std::string& id);
    awaitable<bool> confirm_bot_connection(const std::string& bot_peer);
    awaitable<std::shared_ptr<api::Iaccount_WebBrowserSettings>> get_web_browser_settings(
        int64_t hash = 0);
    awaitable<std::shared_ptr<api::Iaccount_WebBrowserSettings>> update_web_browser_settings(
        bool open_external_browser = false, bool display_close_button = false);
    awaitable<std::shared_ptr<api::IUpdates>> toggle_web_browser_settings_exception(
        const std::string& url,
        bool delete_exception = false,
        std::optional<bool> open_external_browser = std::nullopt);
    awaitable<std::shared_ptr<api::Iaccount_WebBrowserSettings>>
        delete_web_browser_settings_exceptions();
    awaitable<std::shared_ptr<api::Iauth_SentCode>> request_sim_bind(
        std::shared_ptr<api::ICodeSettings> settings = nullptr);
    awaitable<std::shared_ptr<api::IUpdates>> confirm_sim_bind(
        const std::string& phone_code_hash,
        const std::string& phone_code,
        std::shared_ptr<api::IInputSimInfo> sim = nullptr);
    awaitable<std::shared_ptr<api::Iaccount_SimBindChallenge>> request_sim_bind_outbound();
    awaitable<std::shared_ptr<api::IUpdates>> confirm_sim_bind_outbound(const std::string& token);
    awaitable<std::shared_ptr<api::IUpdates>> report_sim_bind_diagnostics(
        const std::vector<std::shared_ptr<api::IInputSimBindDiagnosticEvent>>& events);

    // Expose typed entity extraction for testing & downstream tools
    void cache_entities_from_object(const std::shared_ptr<api::ITLObject>& obj,
                                    const std::string& username_hint = "");

    // Typed facade over all 913 generated Layer 237 RPC methods
    api::ClientApi api();

private:
    struct DcWaiter {
        boost::asio::steady_timer timer;
        bool granted = false;
        bool abandoned = false;
        explicit DcWaiter(const boost::asio::any_io_executor& ex)
            : timer(ex, boost::asio::steady_timer::time_point::max()) {}
    };

    struct DcClientState {
        int dc_id = 0;
        net::TcpTransport transport;
        std::unique_ptr<mtproto::MtprotoSession> session;
        bool initialized = false;
        bool busy = false;
        bool closed = false;
        std::deque<std::shared_ptr<DcWaiter>> waiters;

        DcClientState(boost::asio::io_context& io, int dc, std::optional<net::ProxyConfig> proxy)
            : dc_id(dc), transport(io) {
            if (proxy.has_value()) {
                transport.set_proxy(*proxy);
            }
        }
    };

    awaitable<std::vector<uint8_t>> invoke_once(std::vector<uint8_t> payload);
    awaitable<std::vector<uint8_t>> invoke_dc_direct(std::shared_ptr<DcClientState> state,
                                                     const std::vector<uint8_t>& payload,
                                                     bool apply_wrap);
    awaitable<void> retry_pending_rpc(std::shared_ptr<PendingRpc> pending, uint64_t expected_gen);
    awaitable<void> keep_alive_loop(uint64_t expected_gen);
    void fail_all_pending(const std::string& reason);
    void process_container_or_message(uint64_t msg_id, mtproto::BinaryReader& reader,
                                      uint32_t constructor_id, int depth = 0);
    void process_message(uint64_t msg_id, mtproto::BinaryReader& reader,
                         uint32_t constructor_id, int depth = 0);
    void dispatch_updates(const std::shared_ptr<api::ITLObject>& obj);
    void dispatch_single_update(const std::shared_ptr<api::IUpdate>& upd);
    void dispatch_message_event(const std::shared_ptr<api::IMessage>& msg_iface, bool is_edit);
    void cache_user_obj(const std::shared_ptr<api::IUser>& user_iface);
    void cache_chat_obj(const std::shared_ptr<api::IChat>& chat_iface, const std::string& hint = "");
    static std::shared_ptr<api::IReplyMarkup> build_inline_markup(
        const std::optional<std::vector<std::vector<InlineButton>>>& keyboard);

    awaitable<std::shared_ptr<api::IInputUser>> resolve_input_user_async(
        const std::string& peer, const char* caller);
    awaitable<std::shared_ptr<api::IInputChannel>> resolve_input_channel_async(
        const std::string& peer, const char* caller);
    awaitable<std::vector<std::shared_ptr<api::IInputPeer>>> resolve_peers_async(
        const std::vector<std::string>& peers);
    awaitable<std::vector<std::shared_ptr<api::IInputChannel>>> resolve_input_channels_async(
        const std::vector<std::string>& peers, const char* caller);
    awaitable<std::vector<std::shared_ptr<api::IInputDialogPeer>>> resolve_dialog_peers_async(
        const std::vector<std::string>& peers);
    awaitable<std::vector<std::shared_ptr<api::IInputUser>>> resolve_input_users_async(
        const std::vector<std::string>& peers, const char* caller);
    awaitable<std::shared_ptr<api::IInputCheckPasswordSRP>> build_srp_password_async(
        const std::string& password);
    awaitable<void> leave_channel_internal(int64_t channel_id, int64_t access_hash);
    awaitable<void> delete_chat_user_internal(int64_t chat_id);
    awaitable<void> migrate_and_connect(int target_dc);
    awaitable<std::shared_ptr<DcClientState>> get_or_connect_dc(int target_dc);
    void log(LogLevel level, const std::string& msg) const;
    void update_local_state(int32_t pts, int32_t qts, int32_t date, int32_t seq);
    void notify_connection_state(bool connected);
    static bool is_custom_emoji_rpc_error(const RpcException& e);
    static std::vector<std::shared_ptr<api::IMessageEntity>> strip_custom_emoji_entities(
        const std::vector<std::shared_ptr<api::IMessageEntity>>& entities);

    ClientConfig config_;
    boost::asio::io_context& io_context_;
    net::TcpTransport transport_;
    std::unique_ptr<mtproto::MtprotoSession> session_;
    SqliteSession db_;
    storage::EntityCache entity_cache_;

    std::shared_ptr<bool> alive_flag_ = std::make_shared<bool>(true);
    boost::asio::steady_timer keep_alive_timer_;
    bool is_running_ = false;
    bool manually_disconnected_ = false;
    bool connection_initialized_ = false;
    bool already_authorized_from_send_code_ = false;
    bool last_notified_connected_ = false;
    uint32_t keep_alive_ticks_ = 0;
    uint64_t session_generation_ = 0;
    std::set<std::shared_ptr<boost::asio::steady_timer>> active_sleep_timers_;
    std::vector<std::shared_ptr<boost::asio::steady_timer>> receive_loop_waiters_;
    SqliteSession::UpdatesState updates_state_;

    std::string phone_code_hash_;
    std::shared_ptr<api::user> self_user_;
    std::vector<uint64_t> unacked_msgs_;
    std::map<uint64_t, std::shared_ptr<PendingRpc>> pending_rpcs_;
    std::map<int, std::shared_ptr<DcClientState>> dc_pool_;
    std::map<int64_t, int32_t> channel_pts_;

    std::function<void(uint64_t user_id, std::string data)> callback_query_handler_;
    std::function<void(const CallbackQueryEvent&)> callback_query_ex_handler_;
    std::function<void(const MessageEvent&)> new_message_handler_;
    std::function<void(const MessageEvent&)> edit_message_handler_;
    std::function<void(const InlineQueryEvent&)> inline_query_handler_;
    std::function<void(const std::shared_ptr<api::IUpdate>&)> raw_update_handler_;
    std::function<void(const std::vector<int32_t>&, int64_t)> deleted_messages_handler_;
    std::function<void(bool)> connection_state_handler_;
};

} // namespace auragram

#include "auragram/media/file_manager.hpp"
#include "auragram/api/methods.hpp"

namespace auragram {
inline api::ClientApi TelegramClient::api() { return api::ClientApi(*this); }
} // namespace auragram
