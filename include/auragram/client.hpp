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
    int32_t layer = 229;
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
        const std::string& peer, const std::string& query = "", int32_t limit = 50);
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
        const std::string& channel_peer, bool enabled, bool tabs = false);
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

    // Expose typed entity extraction for testing & downstream tools
    void cache_entities_from_object(const std::shared_ptr<api::ITLObject>& obj,
                                    const std::string& username_hint = "");

    // Typed facade over all 1656 generated Layer 229 RPC methods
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
