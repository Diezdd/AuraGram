#include "auragram/client.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/experimental/awaitable_operators.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/use_awaitable.hpp>

namespace auragram {

namespace {

void populate_text_and_entities(
    const std::string& text,
    const MessageSendOptions& opts,
    std::string& out_message,
    std::optional<std::vector<std::shared_ptr<api::IMessageEntity>>>& out_entities) {
    if (opts.parse_mode == ParseMode::Html && !opts.entities.has_value()) {
        auto parsed = parse_html(text);
        out_message = std::move(parsed.text);
        if (!parsed.entities.empty()) {
            out_entities = std::move(parsed.entities);
        }
        return;
    }
    out_message = text;
    if (opts.entities.has_value() && !opts.entities->empty()) {
        out_entities = opts.entities;
    }
}

void populate_text_and_entities(
    const std::string& text,
    const MessageSendOptions& opts,
    std::optional<std::string>& out_message,
    std::optional<std::vector<std::shared_ptr<api::IMessageEntity>>>& out_entities) {
    std::string msg;
    populate_text_and_entities(text, opts, msg, out_entities);
    out_message = std::move(msg);
}

std::shared_ptr<api::ITextWithEntities> make_text_with_entities_from_html(const std::string& html) {
    auto parsed = parse_html(html);
    auto tw = std::make_shared<api::textWithEntities>();
    tw->text = std::move(parsed.text);
    tw->entities = std::move(parsed.entities);
    return tw;
}

std::shared_ptr<api::IInputDocument> make_input_document(
    const std::shared_ptr<api::IDocument>& doc, const char* caller) {
    auto d = std::dynamic_pointer_cast<api::document>(doc);
    if (!d) {
        throw std::invalid_argument(std::string(caller) + ": expected non-empty document");
    }
    auto in_doc = std::make_shared<api::inputDocument>();
    in_doc->id = d->id;
    in_doc->access_hash = d->access_hash;
    in_doc->file_reference = d->file_reference;
    return in_doc;
}

std::shared_ptr<api::IInputPhoto> make_input_photo(
    const std::shared_ptr<api::IPhoto>& ph, const char* caller) {
    auto p = std::dynamic_pointer_cast<api::photo>(ph);
    if (!p) {
        throw std::invalid_argument(std::string(caller) + ": expected non-empty photo");
    }
    auto in_photo = std::make_shared<api::inputPhoto>();
    in_photo->id = p->id;
    in_photo->access_hash = p->access_hash;
    in_photo->file_reference = p->file_reference;
    return in_photo;
}

std::shared_ptr<api::IInputStickerSet> make_input_sticker_set(const std::string& short_name) {
    auto ss = std::make_shared<api::inputStickerSetShortName>();
    ss->short_name = short_name;
    return ss;
}

std::shared_ptr<api::IInputChatlist> make_input_chatlist(int32_t filter_id) {
    auto cl = std::make_shared<api::inputChatlistDialogFilter>();
    cl->filter_id = filter_id;
    return cl;
}

std::shared_ptr<api::IInputCollectible> make_input_collectible(const std::string& value) {
    std::string trimmed = value;
    while (!trimmed.empty() && trimmed.front() == '@') {
        trimmed.erase(trimmed.begin());
    }
    const bool looks_like_phone = !trimmed.empty() &&
        (trimmed.front() == '+' || std::isdigit(static_cast<unsigned char>(trimmed.front())));
    if (looks_like_phone && value.find('@') == std::string::npos) {
        auto phone = std::make_shared<api::inputCollectiblePhone>();
        phone->phone = trimmed;
        return phone;
    }
    auto uname = std::make_shared<api::inputCollectibleUsername>();
    uname->username = std::move(trimmed);
    return uname;
}

std::shared_ptr<api::chatAdminRights> make_chat_admin_rights(const ChatAdminRights& cfg) {
    auto rights = std::make_shared<api::chatAdminRights>();
    rights->change_info = cfg.change_info;
    rights->post_messages = cfg.post_messages;
    rights->edit_messages = cfg.edit_messages;
    rights->delete_messages = cfg.delete_messages;
    rights->ban_users = cfg.ban_users;
    rights->invite_users = cfg.invite_users;
    rights->pin_messages = cfg.pin_messages;
    rights->add_admins = cfg.add_admins;
    rights->anonymous = cfg.anonymous;
    rights->manage_call = cfg.manage_call;
    rights->other = cfg.other;
    rights->manage_topics = cfg.manage_topics;
    rights->post_stories = cfg.post_stories;
    rights->edit_stories = cfg.edit_stories;
    rights->delete_stories = cfg.delete_stories;
    rights->manage_direct_messages = cfg.manage_direct_messages;
    rights->manage_ranks = cfg.manage_ranks;
    rights->manage_linked_peers = cfg.manage_linked_peers;
    rights->manage_welcome_messages = cfg.manage_welcome_messages;
    return rights;
}

std::shared_ptr<api::IDataJSON> make_data_json(const std::string& json) {
    auto d = std::make_shared<api::dataJSON>();
    d->data = json;
    return d;
}

std::shared_ptr<api::IInputEncryptedChat> make_input_encrypted_chat(
    int32_t chat_id, int64_t access_hash) {
    auto ec = std::make_shared<api::inputEncryptedChat>();
    ec->chat_id = chat_id;
    ec->access_hash = access_hash;
    return ec;
}

std::shared_ptr<api::IInputDialogPeer> make_input_dialog_peer(
    std::shared_ptr<api::IInputPeer> peer) {
    auto dp = std::make_shared<api::inputDialogPeer>();
    dp->peer = std::move(peer);
    return dp;
}

std::shared_ptr<api::IInputGroupCall> make_input_group_call(
    int64_t call_id, int64_t access_hash) {
    auto gc = std::make_shared<api::inputGroupCall>();
    gc->id = call_id;
    gc->access_hash = access_hash;
    return gc;
}

std::shared_ptr<api::IInputPhoneCall> make_input_phone_call(
    int64_t call_id, int64_t access_hash) {
    auto pc = std::make_shared<api::inputPhoneCall>();
    pc->id = call_id;
    pc->access_hash = access_hash;
    return pc;
}

std::shared_ptr<api::ICodeSettings> make_code_settings_or_default(
    std::shared_ptr<api::ICodeSettings> settings) {
    return settings ? std::move(settings) : std::make_shared<api::codeSettings>();
}

std::string event_peer_string(int64_t chat_id, storage::EntityType peer_type) {
    if (peer_type == storage::EntityType::CHANNEL && chat_id > 0) {
        return "-100" + std::to_string(chat_id);
    }
    if (peer_type == storage::EntityType::CHAT && chat_id > 0) {
        return std::to_string(-chat_id);
    }
    return std::to_string(chat_id);
}

int64_t normalize_bot_api_channel_id(int64_t raw_id, bool* was_supergroup = nullptr) {
    if (was_supergroup) *was_supergroup = false;
    if (raw_id >= 0) return raw_id;
    std::string id_str = std::to_string(raw_id);
    if (id_str.rfind("-100", 0) == 0 && id_str.size() > 4) {
        if (was_supergroup) *was_supergroup = true;
        return std::stoll(id_str.substr(4));
    }
    return -raw_id;
}

std::string pick_username(const std::optional<std::string>& primary,
                          const std::optional<std::vector<std::shared_ptr<api::IUsername>>>& extra) {
    if (primary.has_value() && !primary->empty()) {
        return *primary;
    }
    if (extra.has_value()) {
        for (const auto& u_iface : *extra) {
            if (auto u = std::dynamic_pointer_cast<api::username>(u_iface)) {
                if (u->active && !u->username.empty()) {
                    return u->username;
                }
            }
        }
    }
    return "";
}

int64_t extract_peer_id_from_tl(const std::shared_ptr<api::IPeer>& peer) {
    if (!peer) return 0;
    if (auto u = std::dynamic_pointer_cast<api::peerUser>(peer)) return u->user_id;
    if (auto c = std::dynamic_pointer_cast<api::peerChat>(peer)) return c->chat_id;
    if (auto ch = std::dynamic_pointer_cast<api::peerChannel>(peer)) return ch->channel_id;
    return 0;
}

} // namespace

// --- SqliteSession ---

SqliteSession::SqliteSession(const std::string& path,
                             int default_dc_id,
                             std::string session_key,
                             bool bind_to_machine)
    : dc_id(default_dc_id),
      enc_key_material_(std::move(session_key)),
      bind_to_machine_(bind_to_machine) {
    if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK) {
        std::string err = db_ ? sqlite3_errmsg(db_) : "unknown error";
        if (db_) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        throw std::runtime_error("Failed to open SQLite database: " + err);
    }

    sqlite3_busy_timeout(db_, 5000);
    sqlite3_exec(db_, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "PRAGMA synchronous=NORMAL;", nullptr, nullptr, nullptr);

    const char* init_sql =
        "CREATE TABLE IF NOT EXISTS session ("
        "id INTEGER PRIMARY KEY, dc_id INTEGER, auth_key BLOB, server_salt INTEGER, time_offset INTEGER"
        ");"
        "CREATE TABLE IF NOT EXISTS dc_keys ("
        "dc_id INTEGER PRIMARY KEY, auth_key BLOB, server_salt INTEGER, time_offset INTEGER"
        ");"
        "CREATE TABLE IF NOT EXISTS updates_state ("
        "id INTEGER PRIMARY KEY, pts INTEGER, qts INTEGER, date INTEGER, seq INTEGER"
        ");"
        "CREATE TABLE IF NOT EXISTS session_meta ("
        "k TEXT PRIMARY KEY, v BLOB"
        ");"
        "CREATE TABLE IF NOT EXISTS channel_pts ("
        "channel_id INTEGER PRIMARY KEY, pts INTEGER"
        ");";

    char* err_msg = nullptr;
    if (sqlite3_exec(db_, init_sql, nullptr, nullptr, &err_msg) != SQLITE_OK) {
        std::string err = err_msg ? err_msg : "unknown error";
        if (err_msg) sqlite3_free(err_msg);
        throw std::runtime_error("Failed to initialize SQLite session tables: " + err);
    }
}

SqliteSession::~SqliteSession() {
    if (!auth_key.empty()) {
        crypto::secure_zero(auth_key.data(), auth_key.size());
    }
    if (!master_key_.empty()) {
        crypto::secure_zero(master_key_.data(), master_key_.size());
    }
    if (!enc_key_material_.empty()) {
        crypto::secure_zero(enc_key_material_.data(), enc_key_material_.size());
    }
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

void SqliteSession::configure_encryption(std::string session_key, bool bind_to_machine) {
    if (!master_key_.empty()) {
        crypto::secure_zero(master_key_.data(), master_key_.size());
        master_key_.clear();
    }
    if (!enc_key_material_.empty()) {
        crypto::secure_zero(enc_key_material_.data(), enc_key_material_.size());
    }
    enc_key_material_ = std::move(session_key);
    bind_to_machine_ = bind_to_machine;
}

bool SqliteSession::encryption_enabled() const noexcept {
    return !enc_key_material_.empty() || bind_to_machine_;
}

void SqliteSession::ensure_master_key() {
    if (!encryption_enabled() || master_key_.size() == 32) {
        return;
    }

    std::vector<uint8_t> salt;
    {
        const char* sel = "SELECT v FROM session_meta WHERE k = 'enc_salt';";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sel, -1, &stmt, nullptr) == SQLITE_OK) {
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                const void* blob = sqlite3_column_blob(stmt, 0);
                const int bytes = sqlite3_column_bytes(stmt, 0);
                if (blob && bytes == 16) {
                    const auto* p = static_cast<const uint8_t*>(blob);
                    salt.assign(p, p + bytes);
                }
            }
            sqlite3_finalize(stmt);
        }
    }

    if (salt.size() != 16) {
        salt = crypto::random_bytes(16);
        const char* ins = "INSERT OR REPLACE INTO session_meta (k, v) VALUES ('enc_salt', ?);";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, ins, -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error(std::string("SqliteSession meta prepare failed: ") + sqlite3_errmsg(db_));
        }
        sqlite3_bind_blob(stmt, 1, salt.data(), static_cast<int>(salt.size()), SQLITE_TRANSIENT);
        const int rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_DONE) {
            throw std::runtime_error(std::string("SqliteSession meta step failed: ") + sqlite3_errmsg(db_));
        }
    }

    std::vector<uint8_t> ikm(enc_key_material_.begin(), enc_key_material_.end());
    ikm.push_back(0x00);
    if (bind_to_machine_) {
        const std::string fp = crypto::machine_fingerprint();
        ikm.insert(ikm.end(), fp.begin(), fp.end());
    }
    master_key_ = crypto::pbkdf2_hmac_sha256(ikm, salt, 100000, 32);
    if (!ikm.empty()) {
        crypto::secure_zero(ikm.data(), ikm.size());
    }
}

std::vector<uint8_t> SqliteSession::encode_auth_key(int dc, const std::vector<uint8_t>& key) {
    if (!encryption_enabled() || key.empty()) {
        return key;
    }
    ensure_master_key();
    const std::string aad_str = "auragram.dc:" + std::to_string(dc);
    std::vector<uint8_t> aad(aad_str.begin(), aad_str.end());
    return crypto::aes_256_gcm_encrypt(key, master_key_, aad);
}

bool SqliteSession::decode_auth_key(int dc, const uint8_t* ptr, int len, std::vector<uint8_t>& out) {
    if (!ptr || len <= 0) {
        out.clear();
        return false;
    }
    const bool has_magic = (len >= 4 && ptr[0] == 'A' && ptr[1] == 'G' && ptr[2] == '1' && ptr[3] == 0x01);
    if (has_magic) {
        if (!encryption_enabled()) {
            // Stealth failure: act like an expired/absent session
            out.clear();
            return false;
        }
        ensure_master_key();
        std::vector<uint8_t> blob(ptr, ptr + len);
        const std::string aad_str = "auragram.dc:" + std::to_string(dc);
        std::vector<uint8_t> aad(aad_str.begin(), aad_str.end());
        auto dec = crypto::aes_256_gcm_decrypt(blob, master_key_, aad);
        if (!dec.has_value() || dec->size() < 136) {
            // Stealth failure: do not reveal key/machine mismatch
            out.clear();
            return false;
        }
        out = std::move(*dec);
        return true;
    }
    if (len >= 136) {
        out.assign(ptr, ptr + len);
        return true;
    }
    out.clear();
    return false;
}

bool SqliteSession::load() {
    const char* sql = "SELECT dc_id, auth_key, server_salt, time_offset FROM session WHERE id = 1;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        dc_id = sqlite3_column_int(stmt, 0);
        const void* blob = sqlite3_column_blob(stmt, 1);
        const int blob_bytes = sqlite3_column_bytes(stmt, 1);
        ok = decode_auth_key(dc_id, static_cast<const uint8_t*>(blob), blob_bytes, auth_key);
        if (ok) {
            server_salt = static_cast<uint64_t>(sqlite3_column_int64(stmt, 2));
            time_offset = sqlite3_column_int64(stmt, 3);
        } else {
            server_salt = 0;
            time_offset = 0;
        }
    }
    sqlite3_finalize(stmt);
    return ok;
}

void SqliteSession::save(int dc, const std::vector<uint8_t>& key, uint64_t salt, int64_t toffset) {
    const auto stored_key = encode_auth_key(dc, key);
    const char* sql =
        "INSERT OR REPLACE INTO session (id, dc_id, auth_key, server_salt, time_offset) "
        "VALUES (1, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(std::string("SqliteSession::save prepare failed: ") + sqlite3_errmsg(db_));
    }

    sqlite3_bind_int(stmt, 1, dc);
    if (stored_key.empty()) {
        sqlite3_bind_null(stmt, 2);
    } else {
        sqlite3_bind_blob(stmt, 2, stored_key.data(), static_cast<int>(stored_key.size()), SQLITE_TRANSIENT);
    }
    sqlite3_bind_int64(stmt, 3, static_cast<sqlite3_int64>(salt));
    sqlite3_bind_int64(stmt, 4, static_cast<sqlite3_int64>(toffset));
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("SqliteSession::save step failed: ") + sqlite3_errmsg(db_));
    }

    if (!key.empty()) {
        save_dc(dc, key, salt, toffset);
    }

    dc_id = dc;
    auth_key = key;
    server_salt = salt;
    time_offset = toffset;
}

bool SqliteSession::import_telethon_session(const std::string& telethon_session_path) {
    sqlite3* src = nullptr;
    if (sqlite3_open_v2(telethon_session_path.c_str(), &src, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        if (src) sqlite3_close(src);
        return false;
    }
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT dc_id, auth_key FROM sessions WHERE auth_key IS NOT NULL LIMIT 1;";
    bool imported = false;
    if (sqlite3_prepare_v2(src, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            int dc = sqlite3_column_int(stmt, 0);
            const void* blob = sqlite3_column_blob(stmt, 1);
            int len = sqlite3_column_bytes(stmt, 1);
            if (dc > 0 && blob && len > 0) {
                const auto* ptr = static_cast<const uint8_t*>(blob);
                std::vector<uint8_t> key(ptr, ptr + len);
                save(dc, key, 0, 0);
                imported = true;
            }
        }
        sqlite3_finalize(stmt);
    }
    sqlite3_close(src);
    return imported;
}

bool SqliteSession::load_dc(int dc, std::vector<uint8_t>& out_key, uint64_t& out_salt, int64_t& out_toffset) {
    if (dc == dc_id && auth_key.size() >= 136) {
        out_key = auth_key;
        out_salt = server_salt;
        out_toffset = time_offset;
        return true;
    }

    const char* sql = "SELECT auth_key, server_salt, time_offset FROM dc_keys WHERE dc_id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, dc);

    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const void* blob = sqlite3_column_blob(stmt, 0);
        const int blob_bytes = sqlite3_column_bytes(stmt, 0);
        ok = decode_auth_key(dc, static_cast<const uint8_t*>(blob), blob_bytes, out_key);
        if (ok) {
            out_salt = static_cast<uint64_t>(sqlite3_column_int64(stmt, 1));
            out_toffset = sqlite3_column_int64(stmt, 2);
        } else {
            out_salt = 0;
            out_toffset = 0;
        }
    }
    sqlite3_finalize(stmt);
    return ok;
}

void SqliteSession::save_dc(int dc, const std::vector<uint8_t>& key, uint64_t salt, int64_t toffset) {
    const auto stored_key = encode_auth_key(dc, key);
    const char* sql =
        "INSERT OR REPLACE INTO dc_keys (dc_id, auth_key, server_salt, time_offset) "
        "VALUES (?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(std::string("SqliteSession::save_dc prepare failed: ") + sqlite3_errmsg(db_));
    }

    sqlite3_bind_int(stmt, 1, dc);
    if (stored_key.empty()) {
        sqlite3_bind_null(stmt, 2);
    } else {
        sqlite3_bind_blob(stmt, 2, stored_key.data(), static_cast<int>(stored_key.size()), SQLITE_TRANSIENT);
    }
    sqlite3_bind_int64(stmt, 3, static_cast<sqlite3_int64>(salt));
    sqlite3_bind_int64(stmt, 4, static_cast<sqlite3_int64>(toffset));
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("SqliteSession::save_dc step failed: ") + sqlite3_errmsg(db_));
    }
}

bool SqliteSession::load_updates_state(UpdatesState& out) {
    const char* sql = "SELECT pts, qts, date, seq FROM updates_state WHERE id = 1;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }
    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        out.pts = sqlite3_column_int(stmt, 0);
        out.qts = sqlite3_column_int(stmt, 1);
        out.date = sqlite3_column_int(stmt, 2);
        out.seq = sqlite3_column_int(stmt, 3);
        ok = true;
    }
    sqlite3_finalize(stmt);
    return ok;
}

void SqliteSession::save_updates_state(const UpdatesState& st) {
    const char* sql =
        "INSERT OR REPLACE INTO updates_state (id, pts, qts, date, seq) "
        "VALUES (1, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(std::string("SqliteSession::save_updates_state prepare failed: ") + sqlite3_errmsg(db_));
    }
    sqlite3_bind_int(stmt, 1, st.pts);
    sqlite3_bind_int(stmt, 2, st.qts);
    sqlite3_bind_int(stmt, 3, st.date);
    sqlite3_bind_int(stmt, 4, st.seq);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("SqliteSession::save_updates_state step failed: ") + sqlite3_errmsg(db_));
    }
}

std::map<int64_t, int32_t> SqliteSession::load_channel_pts() {
    std::map<int64_t, int32_t> res;
    const char* sql = "SELECT channel_id, pts FROM channel_pts;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return res;
    }
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        int64_t ch_id = sqlite3_column_int64(stmt, 0);
        int32_t pts = sqlite3_column_int(stmt, 1);
        if (ch_id != 0 && pts > 0) res[ch_id] = pts;
    }
    sqlite3_finalize(stmt);
    return res;
}

void SqliteSession::save_channel_pt(int64_t channel_id, int32_t pts) {
    if (channel_id == 0 || pts <= 0) return;
    const char* sql = "INSERT OR REPLACE INTO channel_pts (channel_id, pts) VALUES (?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return;
    sqlite3_bind_int64(stmt, 1, channel_id);
    sqlite3_bind_int(stmt, 2, pts);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
}

// --- parse_chat_link ---

ParsedChatLink parse_chat_link(std::string str) {
    while (!str.empty() && static_cast<unsigned char>(str.front()) <= 32) {
        str.erase(str.begin());
    }
    while (!str.empty() && static_cast<unsigned char>(str.back()) <= 32) {
        str.pop_back();
    }

    ParsedChatLink res;

    auto starts_with_ci = [](const std::string& s, const std::string& prefix) -> bool {
        if (s.size() < prefix.size()) return false;
        for (size_t i = 0; i < prefix.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(s[i])) !=
                std::tolower(static_cast<unsigned char>(prefix[i]))) {
                return false;
            }
        }
        return true;
    };

    auto get_query_param = [](const std::string& query, const std::string& key) -> std::optional<std::string> {
        size_t pos = 0;
        while (pos < query.size()) {
            size_t amp = query.find('&', pos);
            std::string part = (amp == std::string::npos) ? query.substr(pos) : query.substr(pos, amp - pos);
            size_t eq = part.find('=');
            if (eq != std::string::npos) {
                std::string k = part.substr(0, eq);
                std::string v = part.substr(eq + 1);
                bool eq_ci = (k.size() == key.size());
                if (eq_ci) {
                    for (size_t i = 0; i < k.size(); ++i) {
                        if (std::tolower(static_cast<unsigned char>(k[i])) !=
                            std::tolower(static_cast<unsigned char>(key[i]))) {
                            eq_ci = false;
                            break;
                        }
                    }
                }
                if (eq_ci) {
                    while (!v.empty() && v.back() == '/') v.pop_back();
                    return v;
                }
            }
            if (amp == std::string::npos) break;
            pos = amp + 1;
        }
        return std::nullopt;
    };

    auto strip_tg_scheme = [&](const std::string& s) -> std::optional<std::string> {
        if (starts_with_ci(s, "tg://")) return s.substr(5);
        if (starts_with_ci(s, "tg:")) return s.substr(3);
        return std::nullopt;
    };

    if (auto tg_rest = strip_tg_scheme(str)) {
        size_t hash_pos = tg_rest->find('#');
        std::string without_frag = (hash_pos == std::string::npos) ? *tg_rest : tg_rest->substr(0, hash_pos);
        size_t q_pos = without_frag.find('?');
        std::string action = (q_pos == std::string::npos) ? without_frag : without_frag.substr(0, q_pos);
        while (!action.empty() && action.back() == '/') action.pop_back();
        std::string query = (q_pos == std::string::npos) ? "" : without_frag.substr(q_pos + 1);

        if (starts_with_ci(action, "join") && action.size() == 4) {
            if (auto inv = get_query_param(query, "invite")) {
                res.type = ChatLinkType::InviteHash;
                res.value = *inv;
                return res;
            }
        } else if (starts_with_ci(action, "resolve") && action.size() == 7) {
            if (auto dom = get_query_param(query, "domain")) {
                if (!dom->empty() && dom->front() == '@') dom->erase(0, 1);
                res.type = ChatLinkType::Username;
                res.value = *dom;
                return res;
            }
        }
    }

    if (starts_with_ci(str, "https://")) {
        str = str.substr(8);
    } else if (starts_with_ci(str, "http://")) {
        str = str.substr(7);
    }

    for (const char* dom : {"telegram.me/", "telegram.dog/", "t.me/"}) {
        const std::string dom_s(dom);
        if (starts_with_ci(str, dom_s)) {
            str = str.substr(dom_s.size());
            break;
        }
    }

    size_t q = str.find_first_of("?#");
    if (q != std::string::npos) {
        str = str.substr(0, q);
    }

    if (starts_with_ci(str, "joinchat/")) {
        str = str.substr(9);
        while (!str.empty() && str.back() == '/') str.pop_back();
        if (!str.empty() && str.front() == '+') str.erase(0, 1);
        res.type = ChatLinkType::InviteHash;
        res.value = str;
        return res;
    }

    while (!str.empty() && str.back() == '/') {
        str.pop_back();
    }

    if (!str.empty() && str.front() == '+') {
        str.erase(0, 1);
        res.type = ChatLinkType::InviteHash;
        res.value = str;
        return res;
    }

    if (starts_with_ci(str, "s/")) {
        str = str.substr(2);
    }

    if (starts_with_ci(str, "c/")) {
        std::string cid_str = str.substr(2);
        size_t slash = cid_str.find('/');
        if (slash != std::string::npos) {
            cid_str = cid_str.substr(0, slash);
        }
        try {
            size_t idx = 0;
            const long long val = std::stoll(cid_str, &idx);
            if (!cid_str.empty() && idx == cid_str.size()) {
                res.chat_id = val;
                res.type = ChatLinkType::ChatId;
                res.value = cid_str;
                return res;
            }
        } catch (...) {
        }
    }

    size_t slash = str.find('/');
    if (slash != std::string::npos) {
        str = str.substr(0, slash);
    }

    if (!str.empty() && str.front() == '@') {
        str.erase(0, 1);
    }

    if (str == "-") {
        res.type = ChatLinkType::Username;
        res.value = "";
        return res;
    }

    bool is_num = !str.empty();
    size_t start_idx = 0;
    if (is_num && str[0] == '-') {
        if (str.size() == 1) is_num = false;
        start_idx = 1;
    }
    for (size_t i = start_idx; i < str.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(str[i]))) {
            is_num = false;
            break;
        }
    }
    if (is_num && !str.empty()) {
        try {
            res.chat_id = std::stoll(str);
            res.type = ChatLinkType::ChatId;
            res.value = str;
            return res;
        } catch (...) {
        }
    }

    res.type = ChatLinkType::Username;
    res.value = str;
    return res;
}

// --- TelegramClient ---

TelegramClient::TelegramClient(boost::asio::io_context& io_context,
                               std::optional<net::ProxyConfig> proxy)
    : TelegramClient(io_context, [&]() {
          ClientConfig cfg;
          cfg.proxy = std::move(proxy);
          return cfg;
      }()) {}

TelegramClient::TelegramClient(boost::asio::io_context& io_context, ClientConfig config)
    : config_(std::move(config)),
      io_context_(io_context),
      transport_(io_context_),
      db_(config_.session_path, config_.initial_dc_id, config_.session_key, config_.bind_session_to_machine),
      entity_cache_(db_.get_db()),
      keep_alive_timer_(io_context_) {
    transport_.set_transport_mode(config_.transport_mode);
    if (config_.proxy.has_value()) {
        transport_.set_proxy(*config_.proxy);
    }
    db_.load_updates_state(updates_state_);
}

TelegramClient::~TelegramClient() {
    *alive_flag_ = false;
    disconnect();
}

void TelegramClient::log(LogLevel level, const std::string& msg) const {
    if (config_.log_handler) {
        config_.log_handler(level, msg);
        return;
    }
    if (level == LogLevel::Debug) return;
    if (level == LogLevel::Error || level == LogLevel::Warn) {
        std::cerr << "[TelegramClient] " << msg << "\n";
    } else {
        std::cout << "[TelegramClient] " << msg << "\n";
    }
}

void TelegramClient::set_proxy(net::ProxyConfig proxy) {
    config_.proxy = std::move(proxy);
    transport_.set_proxy(*config_.proxy);
}

void TelegramClient::clear_proxy() {
    config_.proxy.reset();
    transport_.clear_proxy();
}

std::pair<std::string, uint16_t> TelegramClient::get_dc_endpoint(int dc_id) const {
    auto it = config_.dc_overrides.find(dc_id);
    if (it != config_.dc_overrides.end()) {
        return it->second;
    }
    return {get_dc_ip(dc_id), 443};
}

std::string TelegramClient::get_dc_ip(int dc_id) const {
    switch (dc_id) {
        case 1: return "149.154.175.50";
        case 2: return "149.154.167.51";
        case 3: return "149.154.175.100";
        case 4: return "149.154.167.91";
        case 5: return "91.108.56.170";
        default: return "149.154.167.51";
    }
}

awaitable<void> TelegramClient::connect_internal() {
    connection_initialized_ = false;
    already_authorized_from_send_code_ = false;
    unacked_msgs_.clear();
    ++session_generation_;
    bool loaded = db_.load() && db_.auth_key.size() >= 136;
    if (channel_pts_.empty()) {
        channel_pts_ = db_.load_channel_pts();
    }
    auto [host, port] = get_dc_endpoint(db_.dc_id);

    log(LogLevel::Info, "Connecting to DC" + std::to_string(db_.dc_id) +
        " (" + host + ":" + std::to_string(port) + ")...");
    co_await transport_.connect(host, port, config_.proxy);

    if (!loaded) {
        log(LogLevel::Info, "Negotiating Auth Key for DC" + std::to_string(db_.dc_id) + "...");
        auth::AuthKeyExchange exchange(transport_, db_.dc_id);
        for (const auto& rk : config_.extra_rsa_keys) {
            exchange.add_rsa_key(rk.fingerprint, rk.n, rk.e, rk.is_old);
        }
        auto auth_result = co_await exchange.execute();

        db_.save(db_.dc_id, auth_result.auth_key, auth_result.server_salt, auth_result.time_offset);
        log(LogLevel::Info, "Auth Key generated and saved.");
    }

    session_ = std::make_unique<mtproto::MtprotoSession>(
        transport_,
        db_.auth_key,
        db_.server_salt,
        db_.time_offset);
}

void TelegramClient::fail_all_pending(const std::string& reason) {
    auto pending_copy = std::move(pending_rpcs_);
    pending_rpcs_.clear();
    for (auto& [id, rpc] : pending_copy) {
        if (!rpc->completed && !rpc->error) {
            rpc->error = std::make_exception_ptr(std::runtime_error(reason));
        }
        rpc->timer.cancel();
    }
}

void TelegramClient::disconnect() {
    manually_disconnected_ = true;
    ++session_generation_;
    is_running_ = false;
    connection_initialized_ = false;
    keep_alive_timer_.cancel();
    unacked_msgs_.clear();
    notify_connection_state(false);
    for (const auto& t : active_sleep_timers_) {
        if (t) t->cancel();
    }
    for (const auto& w : receive_loop_waiters_) {
        if (w) w->cancel();
    }
    receive_loop_waiters_.clear();
    transport_.disconnect();
    fail_all_pending("Disconnected");

    for (auto& [dc, dc_state] : dc_pool_) {
        if (dc_state) {
            dc_state->closed = true;
            dc_state->transport.disconnect();
            dc_state->initialized = false;
            for (auto& w : dc_state->waiters) {
                if (w) w->timer.cancel();
            }
            dc_state->waiters.clear();
        }
    }
    dc_pool_.clear();
}

awaitable<void> TelegramClient::migrate_and_connect(int target_dc) {
    log(LogLevel::Info, "Migrating to DC" + std::to_string(target_dc) + "...");
    disconnect();
    db_.save(target_dc, {}, 0, 0);

    co_await boost::asio::post(io_context_, boost::asio::use_awaitable);
    co_await connect_internal();
    boost::asio::co_spawn(io_context_, run_until_disconnected(), boost::asio::detached);
}

awaitable<bool> TelegramClient::is_user_authorized() {
    if (db_.auth_key.size() < 136 || !session_) {
        co_return false;
    }

    bool try_get_state = false;
    try {
        (void)co_await get_me();
        co_return true;
    } catch (const RpcException& e) {
        if (e.is_auth_error()) {
            co_return false;
        }
        try_get_state = true;
    }

    if (try_get_state) {
        try {
            api::updates_getState gs;
            co_await invoke_generic(gs);
            co_return true;
        } catch (const RpcException& e2) {
            if (e2.is_auth_error()) {
                co_return false;
            }
            throw;
        }
    }
    co_return false;
}

namespace {

bool is_transient_connect_error(const std::exception& e) {
    const std::string msg = e.what();
    return msg.find("Connection closed") != std::string::npos ||
           msg.find("Disconnected") != std::string::npos ||
           msg.find("End of file") != std::string::npos ||
           msg.find("Connection reset") != std::string::npos;
}

awaitable<std::string> run_blocking_string_cb(
    boost::asio::io_context& io,
    std::function<std::string()> fn) {
    auto res = std::make_shared<std::string>();
    auto err = std::make_shared<std::exception_ptr>();
    auto timer = std::make_shared<boost::asio::steady_timer>(io, std::chrono::hours(24));

    std::thread([&io, timer, res, err, f = std::move(fn)]() mutable {
        try {
            *res = f();
        } catch (...) {
            *err = std::current_exception();
        }
        boost::asio::post(io, [timer]() { timer->cancel(); });
    }).detach();

    boost::system::error_code ec;
    co_await timer->async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, ec));
    if (*err) std::rethrow_exception(*err);
    co_return std::move(*res);
}

} // namespace

awaitable<void> TelegramClient::start(std::string phone,
                                      std::function<std::string()> code_callback,
                                      std::function<std::string()> password_callback) {
    if (config_.api_id <= 0 || config_.api_hash.empty()) {
        throw std::invalid_argument("TelegramClient::start requires valid api_id and api_hash");
    }
    db_.load();
    bool authorized = false;
    for (int conn_try = 0; conn_try < 3; ++conn_try) {
        try {
            co_await connect_internal();
            boost::asio::co_spawn(io_context_, run_until_disconnected(), boost::asio::detached);
            authorized = co_await is_user_authorized();
            break;
        } catch (const std::exception& e) {
            if (!is_transient_connect_error(e) || conn_try == 2) {
                throw;
            }
            log(LogLevel::Warn, std::string("Transient connect error in start(), retrying: ") + e.what());
            disconnect();
        }
    }

    if (!authorized) {
        bool sent_ok = false;
        for (int attempt = 0; attempt < 3; ++attempt) {
            std::optional<int> migrate_dc;
            try {
                co_await send_auth_code(phone);
                sent_ok = true;
                break;
            } catch (const RpcException& e) {
                auto new_dc = e.phone_migrate_dc();
                if (!new_dc) new_dc = e.network_migrate_dc();
                if (!new_dc) new_dc = e.user_migrate_dc();
                if (new_dc && attempt < 2) {
                    migrate_dc = *new_dc;
                } else {
                    throw;
                }
            }
            if (migrate_dc) {
                co_await migrate_and_connect(*migrate_dc);
            }
        }
        if (!sent_ok) {
            throw std::runtime_error("TelegramClient::start failed after DC migrations");
        }

        if (already_authorized_from_send_code_) {
            log(LogLevel::Info, "User authorized via auth.sentCodeSuccess.");
            co_return;
        }

        if (!code_callback) {
            throw std::runtime_error("TelegramClient::start requires code_callback when unauthorized");
        }
        std::string code = co_await run_blocking_string_cb(io_context_, code_callback);
        co_await send_sign_in(phone, code, std::move(password_callback));
    } else {
        log(LogLevel::Info, "User already authorized.");
    }
}

awaitable<void> TelegramClient::start_bot(const std::string& bot_token) {
    if (config_.api_id <= 0 || config_.api_hash.empty()) {
        throw std::invalid_argument("TelegramClient::start_bot requires valid api_id and api_hash");
    }
    db_.load();
    bool already_authed = false;
    for (int conn_try = 0; conn_try < 3; ++conn_try) {
        try {
            co_await connect_internal();
            boost::asio::co_spawn(io_context_, run_until_disconnected(), boost::asio::detached);
            already_authed = co_await is_user_authorized();
            break;
        } catch (const std::exception& e) {
            if (!is_transient_connect_error(e) || conn_try == 2) {
                throw;
            }
            log(LogLevel::Warn, std::string("Transient connect error in start_bot(), retrying: ") + e.what());
            disconnect();
        }
    }

    if (already_authed) {
        log(LogLevel::Info, "Bot already authorized.");
        co_return;
    }

    for (int attempt = 0; attempt < 3; ++attempt) {
        api::auth_importBotAuthorization req;
        req.flags = 0;
        req.api_id = config_.api_id;
        req.api_hash = config_.api_hash;
        req.bot_auth_token = bot_token;

        mtproto::BinaryWriter w;
        req.serialize(w);
        auto wrapped = wrap_query(w.release_buffer());

        std::optional<int> migrate_dc;
        try {
            auto resp = co_await invoke(wrapped);
            mtproto::BinaryReader r(resp);
            auto obj = api::ITLObject::deserialize(r);
            auto auth = std::dynamic_pointer_cast<api::auth_authorization>(obj);
            if (!auth) {
                throw std::runtime_error("auth.importBotAuthorization did not return auth.authorization");
            }
            cache_entities_from_object(auth);
            log(LogLevel::Info, "Bot authorized successfully.");
            co_return;
        } catch (const RpcException& e) {
            auto new_dc = e.user_migrate_dc();
            if (!new_dc) new_dc = e.network_migrate_dc();
            if (new_dc && attempt < 2) {
                migrate_dc = *new_dc;
            } else {
                throw;
            }
        }
        if (migrate_dc) {
            co_await migrate_and_connect(*migrate_dc);
        }
    }
    throw std::runtime_error("TelegramClient::start_bot failed after DC migrations");
}

std::vector<uint8_t> TelegramClient::wrap_query_raw(std::vector<uint8_t> query_bytes, bool& initialized_flag) const {
    if (!initialized_flag) {
        api::initConnection init;
        init.api_id = config_.api_id;
        init.device_model = config_.device_model;
        init.system_version = config_.system_version;
        init.app_version = config_.app_version;
        init.system_lang_code = config_.system_lang_code;
        init.lang_pack = config_.lang_pack;
        init.lang_code = config_.lang_code;
        init.flags = 0;
        init.query = std::make_shared<RawQuery>(std::move(query_bytes));

        mtproto::BinaryWriter w2;
        init.serialize(w2);
        auto init_bytes = w2.release_buffer();

        api::invokeWithLayer inv;
        inv.layer = config_.layer;
        inv.query = std::make_shared<RawQuery>(std::move(init_bytes));

        mtproto::BinaryWriter w3;
        inv.serialize(w3);
        initialized_flag = true;
        return w3.release_buffer();
    }
    return query_bytes;
}

std::vector<uint8_t> TelegramClient::wrap_query(std::vector<uint8_t> query_bytes) {
    bool tmp_flag = connection_initialized_;
    return wrap_query_raw(std::move(query_bytes), tmp_flag);
}

awaitable<void> TelegramClient::send_auth_code(std::string phone) {
    already_authorized_from_send_code_ = false;
    auto code_settings = std::make_shared<api::codeSettings>();
    code_settings->flags = 0;

    api::auth_sendCode req;
    req.phone_number = std::move(phone);
    req.api_id = config_.api_id;
    req.api_hash = config_.api_hash;
    req.settings = code_settings;

    mtproto::BinaryWriter w1;
    req.serialize(w1);

    auto wrapped = wrap_query(w1.release_buffer());
    auto response = co_await invoke(wrapped);

    mtproto::BinaryReader r(response);
    auto obj = api::ITLObject::deserialize(r);
    if (auto sent = std::dynamic_pointer_cast<api::auth_sentCode>(obj)) {
        phone_code_hash_ = sent->phone_code_hash;
        log(LogLevel::Info, "sentCode hash received.");
    } else if (auto success = std::dynamic_pointer_cast<api::auth_sentCodeSuccess>(obj)) {
        already_authorized_from_send_code_ = true;
        cache_entities_from_object(success->authorization);
        log(LogLevel::Info, "sentCodeSuccess received; user authorized.");
    } else if (std::dynamic_pointer_cast<api::auth_sentCodePaymentRequired>(obj)) {
        throw std::runtime_error("auth.sendCode returned auth.sentCodePaymentRequired");
    } else {
        throw std::runtime_error("auth.sendCode returned unexpected response type");
    }
}

awaitable<void> TelegramClient::send_sign_in(std::string phone,
                                             std::string code,
                                             std::function<std::string()> password_callback) {
    auto handle_auth_obj = [this](const std::shared_ptr<api::ITLObject>& obj) {
        if (auto auth = std::dynamic_pointer_cast<api::auth_authorization>(obj)) {
            cache_entities_from_object(auth);
            return;
        }
        if (auto signup = std::dynamic_pointer_cast<api::auth_authorizationSignUpRequired>(obj)) {
            std::string terms_text;
            if (signup->terms_of_service.has_value() && *signup->terms_of_service) {
                if (auto tos = std::dynamic_pointer_cast<api::help_termsOfService>(*signup->terms_of_service)) {
                    terms_text = tos->text;
                }
            }
            throw SignUpRequiredException(std::move(terms_text));
        }
        throw std::runtime_error("Expected auth.authorization response");
    };

    api::auth_signIn req;
    req.phone_number = std::move(phone);
    req.phone_code_hash = phone_code_hash_;
    req.phone_code = std::move(code);

    mtproto::BinaryWriter w1;
    req.serialize(w1);
    auto wrapped = wrap_query(w1.release_buffer());

    bool need_2fa = false;
    try {
        auto response = co_await invoke(wrapped);
        mtproto::BinaryReader r(response);
        auto obj = api::ITLObject::deserialize(r);
        handle_auth_obj(obj);
        log(LogLevel::Info, "Logged in successfully.");
        co_return;
    } catch (const RpcException& e) {
        if (e.error_message().find("SESSION_PASSWORD_NEEDED") == std::string::npos) {
            throw;
        }
        if (!password_callback) {
            throw std::runtime_error("2FA password required (SESSION_PASSWORD_NEEDED) but no password callback provided");
        }
        need_2fa = true;
    }

    if (need_2fa) {
        const int max_tries = std::max<int32_t>(1, config_.max_2fa_attempts);
        for (int attempt = 0; attempt < max_tries; ++attempt) {
            api::account_getPassword get_pw;
            mtproto::BinaryWriter gw;
            get_pw.serialize(gw);
            auto pw_resp = co_await invoke(wrap_query(gw.release_buffer()));
            mtproto::BinaryReader pr(pw_resp);
            auto acc_pw = api::account_password::deserialize(pr);

            if (!acc_pw->current_algo.has_value() || !acc_pw->srp_B.has_value() || !acc_pw->srp_id.has_value()) {
                throw std::runtime_error("account.password missing SRP current_algo / srp_B / srp_id");
            }

            auto kdf = std::dynamic_pointer_cast<
                api::passwordKdfAlgoSHA256SHA256PBKDF2HMACSHA512iter100000SHA256ModPow>(*acc_pw->current_algo);
            if (!kdf) {
                throw std::runtime_error("Unsupported Telegram password KDF algorithm");
            }

            auth::SrpInput srp_in;
            srp_in.algo.salt1 = kdf->salt1;
            srp_in.algo.salt2 = kdf->salt2;
            srp_in.algo.g = kdf->g;
            srp_in.algo.p = kdf->p;
            srp_in.srp_B = *acc_pw->srp_B;
            srp_in.srp_id = *acc_pw->srp_id;

            const std::string password = co_await run_blocking_string_cb(io_context_, password_callback);
            auto srp_res = auth::SrpCalculator::calculate(srp_in, password);

            auto input_srp = std::make_shared<api::inputCheckPasswordSRP>();
            input_srp->srp_id = srp_res.srp_id;
            input_srp->A = std::move(srp_res.A);
            input_srp->M1 = std::move(srp_res.M1);

            api::auth_checkPassword chk;
            chk.password = input_srp;
            mtproto::BinaryWriter cw;
            chk.serialize(cw);
            try {
                auto chk_resp = co_await invoke(wrap_query(cw.release_buffer()));
                mtproto::BinaryReader cr(chk_resp);
                auto auth_obj = api::ITLObject::deserialize(cr);
                handle_auth_obj(auth_obj);
                log(LogLevel::Info, "Logged in successfully with 2FA SRP.");
                co_return;
            } catch (const RpcException& e) {
                if (e.error_message().find("PASSWORD_HASH_INVALID") != std::string::npos &&
                    attempt + 1 < max_tries) {
                    log(LogLevel::Warn, "PASSWORD_HASH_INVALID; retrying 2FA password...");
                    continue;
                }
                throw;
            }
        }
    }
}

awaitable<std::shared_ptr<api::auth_authorization>> TelegramClient::sign_up(
    const std::string& phone, const std::string& first_name, const std::string& last_name) {
    api::auth_signUp req;
    req.flags = 0;
    req.no_joined_notifications = false;
    req.phone_number = phone;
    req.phone_code_hash = phone_code_hash_;
    req.first_name = first_name;
    req.last_name = last_name;

    mtproto::BinaryWriter w;
    req.serialize(w);
    auto resp = co_await invoke(wrap_query(w.release_buffer()));
    mtproto::BinaryReader r(resp);
    auto obj = api::ITLObject::deserialize(r);
    auto auth = std::dynamic_pointer_cast<api::auth_authorization>(obj);
    if (!auth) {
        throw std::runtime_error("auth.signUp did not return auth.authorization");
    }
    cache_entities_from_object(auth);
    co_return auth;
}

void TelegramClient::cache_user_obj(const std::shared_ptr<api::IUser>& user_iface) {
    if (auto u = std::dynamic_pointer_cast<api::user>(user_iface)) {
        std::string uname = pick_username(u->username, u->usernames);
        entity_cache_.cache_user(u->id, u->access_hash.value_or(0), uname);
        if (u->self) {
            self_user_ = u;
        }
    }
}

void TelegramClient::cache_chat_obj(const std::shared_ptr<api::IChat>& chat_iface, const std::string& hint) {
    if (auto ch = std::dynamic_pointer_cast<api::channel>(chat_iface)) {
        std::string uname = pick_username(ch->username, ch->usernames);
        if (uname.empty()) uname = hint;
        entity_cache_.cache_channel(ch->id, ch->access_hash.value_or(0), uname);
    } else if (auto cf = std::dynamic_pointer_cast<api::channelForbidden>(chat_iface)) {
        entity_cache_.cache_channel(cf->id, cf->access_hash, hint);
    } else if (auto c = std::dynamic_pointer_cast<api::chat>(chat_iface)) {
        entity_cache_.cache_chat(c->id, 0, hint);
    }
}

void TelegramClient::cache_entities_from_object(const std::shared_ptr<api::ITLObject>& obj,
                                                const std::string& username_hint) {
    if (!obj) return;

    auto cache_vec_users = [this](const std::vector<std::shared_ptr<api::IUser>>& users) {
        for (const auto& u : users) cache_user_obj(u);
    };
    auto cache_vec_chats = [this](const std::vector<std::shared_ptr<api::IChat>>& chats,
                                  const std::string& hint = "",
                                  std::optional<int64_t> target_chat_id = std::nullopt) {
        for (const auto& c : chats) {
            bool match = !target_chat_id.has_value();
            if (target_chat_id.has_value()) {
                if (auto ch = std::dynamic_pointer_cast<api::channel>(c)) match = (ch->id == *target_chat_id);
                else if (auto cf = std::dynamic_pointer_cast<api::channelForbidden>(c)) match = (cf->id == *target_chat_id);
                else if (auto ch2 = std::dynamic_pointer_cast<api::chat>(c)) match = (ch2->id == *target_chat_id);
            }
            cache_chat_obj(c, match ? hint : std::string{});
        }
    };
    // Wrap multi-entity payloads in one SQLite transaction to avoid per-row fsync stalls.
    auto cache_batch = [&](const std::vector<std::shared_ptr<api::IUser>>& users,
                           const std::vector<std::shared_ptr<api::IChat>>& chats) {
        std::optional<storage::EntityCache::BatchGuard> guard;
        if (users.size() + chats.size() > 1) {
            guard.emplace(entity_cache_);
        }
        cache_vec_users(users);
        cache_vec_chats(chats);
    };

    if (auto auth = std::dynamic_pointer_cast<api::auth_authorization>(obj)) {
        cache_user_obj(auth->user);
    } else if (auto resolved = std::dynamic_pointer_cast<api::contacts_resolvedPeer>(obj)) {
        std::optional<int64_t> target_user_id;
        std::optional<int64_t> target_chat_id;
        if (auto pu = std::dynamic_pointer_cast<api::peerUser>(resolved->peer)) {
            target_user_id = pu->user_id;
        } else if (auto pc = std::dynamic_pointer_cast<api::peerChat>(resolved->peer)) {
            target_chat_id = pc->chat_id;
        } else if (auto pch = std::dynamic_pointer_cast<api::peerChannel>(resolved->peer)) {
            target_chat_id = pch->channel_id;
        }
        std::optional<storage::EntityCache::BatchGuard> guard;
        if (resolved->users.size() + resolved->chats.size() > 1) {
            guard.emplace(entity_cache_);
        }
        for (const auto& u_iface : resolved->users) {
            if (auto u = std::dynamic_pointer_cast<api::user>(u_iface)) {
                std::string uname = pick_username(u->username, u->usernames);
                if (uname.empty() && target_user_id && u->id == *target_user_id) {
                    uname = username_hint;
                }
                entity_cache_.cache_user(u->id, u->access_hash.value_or(0), uname);
                if (u->self) self_user_ = u;
            }
        }
        cache_vec_chats(resolved->chats, username_hint, target_chat_id);
    } else if (auto u = std::dynamic_pointer_cast<api::updates>(obj)) {
        cache_batch(u->users, u->chats);
    } else if (auto uc = std::dynamic_pointer_cast<api::updatesCombined>(obj)) {
        cache_batch(uc->users, uc->chats);
    } else if (auto diff = std::dynamic_pointer_cast<api::updates_difference>(obj)) {
        cache_batch(diff->users, diff->chats);
    } else if (auto diffs = std::dynamic_pointer_cast<api::updates_differenceSlice>(obj)) {
        cache_batch(diffs->users, diffs->chats);
    } else if (auto msgs = std::dynamic_pointer_cast<api::messages_messages>(obj)) {
        cache_batch(msgs->users, msgs->chats);
    } else if (auto msgss = std::dynamic_pointer_cast<api::messages_messagesSlice>(obj)) {
        cache_batch(msgss->users, msgss->chats);
    } else if (auto cmsgs = std::dynamic_pointer_cast<api::messages_channelMessages>(obj)) {
        cache_batch(cmsgs->users, cmsgs->chats);
    } else if (auto dlgs = std::dynamic_pointer_cast<api::messages_dialogs>(obj)) {
        cache_batch(dlgs->users, dlgs->chats);
    } else if (auto dlgss = std::dynamic_pointer_cast<api::messages_dialogsSlice>(obj)) {
        cache_batch(dlgss->users, dlgss->chats);
    } else if (auto chats = std::dynamic_pointer_cast<api::messages_chats>(obj)) {
        std::optional<storage::EntityCache::BatchGuard> guard;
        if (chats->chats.size() > 1) guard.emplace(entity_cache_);
        cache_vec_chats(chats->chats);
    } else if (auto chatss = std::dynamic_pointer_cast<api::messages_chatsSlice>(obj)) {
        std::optional<storage::EntityCache::BatchGuard> guard;
        if (chatss->chats.size() > 1) guard.emplace(entity_cache_);
        cache_vec_chats(chatss->chats);
    } else if (auto cf = std::dynamic_pointer_cast<api::messages_chatFull>(obj)) {
        cache_batch(cf->users, cf->chats);
    } else if (auto uf = std::dynamic_pointer_cast<api::users_userFull>(obj)) {
        cache_batch(uf->users, uf->chats);
    } else if (auto inv_alr = std::dynamic_pointer_cast<api::chatInviteAlready>(obj)) {
        cache_chat_obj(inv_alr->chat, username_hint);
    } else if (auto cc = std::dynamic_pointer_cast<api::contacts_contacts>(obj)) {
        std::optional<storage::EntityCache::BatchGuard> guard;
        if (cc->users.size() > 1) guard.emplace(entity_cache_);
        cache_vec_users(cc->users);
    } else if (auto cfnd = std::dynamic_pointer_cast<api::contacts_found>(obj)) {
        cache_batch(cfnd->users, cfnd->chats);
    }
}

constexpr int64_t kTelegramServiceUserId = 777000;

bool is_service_code_message(const std::shared_ptr<api::IMessage>& msg_iface) {
    auto m = std::dynamic_pointer_cast<api::message>(msg_iface);
    if (!m) return false;
    if (extract_peer_id_from_tl(m->peer_id) == kTelegramServiceUserId) return true;
    if (m->from_id.has_value() && extract_peer_id_from_tl(*m->from_id) == kTelegramServiceUserId) return true;
    return false;
}

storage::EntityType extract_peer_type_from_tl(const std::shared_ptr<api::IPeer>& peer) {
    if (std::dynamic_pointer_cast<api::peerChat>(peer)) return storage::EntityType::CHAT;
    if (std::dynamic_pointer_cast<api::peerChannel>(peer)) return storage::EntityType::CHANNEL;
    return storage::EntityType::USER;
}

void extract_reply_info(
    const std::optional<std::shared_ptr<api::IMessageReplyHeader>>& reply_hdr,
    std::optional<int32_t>& out_reply_id,
    std::string& out_quote_text) {
    if (!reply_hdr.has_value() || !*reply_hdr) return;
    if (auto rt = std::dynamic_pointer_cast<api::messageReplyHeader>(*reply_hdr)) {
        out_reply_id = rt->reply_to_msg_id;
        if (rt->quote_text.has_value()) {
            out_quote_text = *rt->quote_text;
        }
    }
}

void TelegramClient::dispatch_message_event(const std::shared_ptr<api::IMessage>& msg_iface, bool is_edit) {
    auto m = std::dynamic_pointer_cast<api::message>(msg_iface);
    if (!m) return;
    if (config_.block_service_codes && is_service_code_message(msg_iface)) {
        return;
    }

    MessageEvent ev;
    ev.msg_id = m->id;
    ev.chat_id = extract_peer_id_from_tl(m->peer_id);
    ev.peer_type = extract_peer_type_from_tl(m->peer_id);
    if (m->from_id.has_value()) {
        ev.sender_id = extract_peer_id_from_tl(*m->from_id);
    } else if (ev.peer_type == storage::EntityType::USER) {
        ev.sender_id = (m->out && self_user_) ? self_user_->id : (m->out ? 0 : ev.chat_id);
    }
    extract_reply_info(m->reply_to, ev.reply_to_msg_id, ev.quote_text);
    ev.text = m->message;
    ev.out = m->out;
    ev.date = m->date;
    ev.raw = m;

    if (is_edit) {
        if (edit_message_handler_) edit_message_handler_(ev);
    } else {
        if (new_message_handler_) new_message_handler_(ev);
    }
}

void TelegramClient::dispatch_single_update(const std::shared_ptr<api::IUpdate>& upd) {
    if (!upd) return;

    if (config_.block_service_codes) {
        if (auto nm = std::dynamic_pointer_cast<api::updateNewMessage>(upd)) {
            if (is_service_code_message(nm->message)) return;
        } else if (auto em = std::dynamic_pointer_cast<api::updateEditMessage>(upd)) {
            if (is_service_code_message(em->message)) return;
        }
    }

    if (raw_update_handler_) {
        raw_update_handler_(upd);
    }

    if (auto nm = std::dynamic_pointer_cast<api::updateNewMessage>(upd)) {
        update_local_state(nm->pts, 0, 0, 0);
        dispatch_message_event(nm->message, false);
    } else if (auto ncm = std::dynamic_pointer_cast<api::updateNewChannelMessage>(upd)) {
        if (auto m = std::dynamic_pointer_cast<api::message>(ncm->message)) {
            int64_t ch_id = extract_peer_id_from_tl(m->peer_id);
            if (ch_id != 0 && ncm->pts > channel_pts_[ch_id]) {
                channel_pts_[ch_id] = ncm->pts;
                try { db_.save_channel_pt(ch_id, ncm->pts); } catch (...) {}
            }
        }
        dispatch_message_event(ncm->message, false);
    } else if (auto em = std::dynamic_pointer_cast<api::updateEditMessage>(upd)) {
        update_local_state(em->pts, 0, 0, 0);
        dispatch_message_event(em->message, true);
    } else if (auto ecm = std::dynamic_pointer_cast<api::updateEditChannelMessage>(upd)) {
        if (auto m = std::dynamic_pointer_cast<api::message>(ecm->message)) {
            int64_t ch_id = extract_peer_id_from_tl(m->peer_id);
            if (ch_id != 0 && ecm->pts > channel_pts_[ch_id]) {
                channel_pts_[ch_id] = ecm->pts;
                try { db_.save_channel_pt(ch_id, ecm->pts); } catch (...) {}
            }
        }
        dispatch_message_event(ecm->message, true);
    } else if (auto dm = std::dynamic_pointer_cast<api::updateDeleteMessages>(upd)) {
        update_local_state(dm->pts, 0, 0, 0);
        if (deleted_messages_handler_) {
            deleted_messages_handler_(dm->messages, 0);
        }
    } else if (auto dcm = std::dynamic_pointer_cast<api::updateDeleteChannelMessages>(upd)) {
        if (deleted_messages_handler_) {
            deleted_messages_handler_(dcm->messages, dcm->channel_id);
        }
    } else if (auto cb = std::dynamic_pointer_cast<api::updateBotCallbackQuery>(upd)) {
        std::string data_str;
        if (cb->data.has_value()) {
            data_str.assign(cb->data->begin(), cb->data->end());
        }
        if (callback_query_handler_) {
            callback_query_handler_(static_cast<uint64_t>(cb->user_id), data_str);
        }
        if (callback_query_ex_handler_) {
            CallbackQueryEvent cev;
            cev.query_id = cb->query_id;
            cev.user_id = cb->user_id;
            cev.peer_id = extract_peer_id_from_tl(cb->peer);
            cev.peer_type = extract_peer_type_from_tl(cb->peer);
            cev.msg_id = cb->msg_id;
            cev.chat_instance = cb->chat_instance;
            cev.data = std::move(data_str);
            callback_query_ex_handler_(cev);
        }
    } else if (auto iq = std::dynamic_pointer_cast<api::updateBotInlineQuery>(upd)) {
        if (inline_query_handler_) {
            InlineQueryEvent ev;
            ev.query_id = iq->query_id;
            ev.user_id = iq->user_id;
            ev.query = iq->query;
            ev.offset = iq->offset;
            inline_query_handler_(ev);
        }
    }
}

void TelegramClient::update_local_state(int32_t pts, int32_t qts, int32_t date, int32_t seq) {
    bool changed = false;
    if (pts > updates_state_.pts) { updates_state_.pts = pts; changed = true; }
    if (qts > updates_state_.qts) { updates_state_.qts = qts; changed = true; }
    if (date > updates_state_.date) { updates_state_.date = date; changed = true; }
    if (seq > updates_state_.seq) { updates_state_.seq = seq; changed = true; }
    if (changed) {
        try {
            db_.save_updates_state(updates_state_);
        } catch (...) {
        }
    }
}

void TelegramClient::dispatch_updates(const std::shared_ptr<api::ITLObject>& obj) {
    if (!obj) return;
    cache_entities_from_object(obj);

    if (std::dynamic_pointer_cast<api::updatesTooLong>(obj)) {
        auto alive = alive_flag_;
        boost::asio::co_spawn(io_context_, [this, alive]() -> awaitable<void> {
            try {
                if (*alive) co_await sync_updates(true);
            } catch (const std::exception& e) {
                if (*alive) log(LogLevel::Warn, std::string("updatesTooLong sync failed: ") + e.what());
            }
        }, boost::asio::detached);
    } else if (auto us = std::dynamic_pointer_cast<api::updateShort>(obj)) {
        update_local_state(0, 0, us->date, 0);
        dispatch_single_update(us->update);
    } else if (auto usm = std::dynamic_pointer_cast<api::updateShortMessage>(obj)) {
        update_local_state(usm->pts, 0, usm->date, 0);
        if (config_.block_service_codes && usm->user_id == kTelegramServiceUserId) {
            return;
        }
        if (new_message_handler_) {
            MessageEvent ev;
            ev.msg_id = usm->id;
            ev.chat_id = usm->user_id;
            ev.peer_type = storage::EntityType::USER;
            ev.sender_id = usm->out ? (self_user_ ? self_user_->id : 0) : usm->user_id;
            extract_reply_info(usm->reply_to, ev.reply_to_msg_id, ev.quote_text);
            ev.text = usm->message;
            ev.out = usm->out;
            ev.date = usm->date;
            new_message_handler_(ev);
        }
    } else if (auto uscm = std::dynamic_pointer_cast<api::updateShortChatMessage>(obj)) {
        update_local_state(uscm->pts, 0, uscm->date, 0);
        if (new_message_handler_) {
            MessageEvent ev;
            ev.msg_id = uscm->id;
            ev.chat_id = uscm->chat_id;
            ev.peer_type = storage::EntityType::CHAT;
            ev.sender_id = uscm->from_id;
            extract_reply_info(uscm->reply_to, ev.reply_to_msg_id, ev.quote_text);
            ev.text = uscm->message;
            ev.out = uscm->out;
            ev.date = uscm->date;
            new_message_handler_(ev);
        }
    } else if (auto u = std::dynamic_pointer_cast<api::updates>(obj)) {
        update_local_state(0, 0, u->date, u->seq);
        for (const auto& item : u->updates) {
            dispatch_single_update(item);
        }
    } else if (auto uc = std::dynamic_pointer_cast<api::updatesCombined>(obj)) {
        update_local_state(0, 0, uc->date, uc->seq);
        for (const auto& item : uc->updates) {
            dispatch_single_update(item);
        }
    }
}

awaitable<void> TelegramClient::retry_pending_rpc(std::shared_ptr<PendingRpc> pending, uint64_t expected_gen) {
    auto alive = alive_flag_;
    try {
        if (!*alive || !is_running_ || expected_gen != session_generation_ ||
            !session_ || !pending || pending->completed) {
            co_return;
        }
        auto prep = session_->prepare_message(pending->payload, true);
        pending->msg_id = prep.msg_id;
        pending_rpcs_[prep.msg_id] = pending;
        co_await transport_.send(prep.wire_packet);
        if (!*alive) co_return;
    } catch (...) {
        if (*alive && expected_gen == session_generation_ && pending && !pending->completed) {
            pending_rpcs_.erase(pending->msg_id);
            pending->error = std::current_exception();
            pending->timer.cancel();
        }
    }
}

void TelegramClient::process_container_or_message(uint64_t msg_id,
                                                  mtproto::BinaryReader& reader,
                                                  uint32_t constructor_id,
                                                  int depth) {
    if (depth > 8) {
        throw std::runtime_error("MTProto container/gzip nesting depth exceeded");
    }
    if (constructor_id == 0x73f1f8dcU) { // msg_container
        const uint32_t count = reader.read_uint32();
        if (count > 4096) {
            throw std::runtime_error("msg_container item count out of bounds");
        }
        for (uint32_t i = 0; i < count; ++i) {
            const uint64_t inner_msg_id = reader.read_uint64();
            (void)reader.read_int32(); // seq_no
            const uint32_t inner_bytes = reader.read_uint32();
            auto raw_inner = reader.read_raw(inner_bytes);
            mtproto::BinaryReader inner_reader(std::move(raw_inner));
            if (inner_reader.remaining() >= 4) {
                const uint32_t inner_id = inner_reader.read_uint32();
                process_container_or_message(inner_msg_id, inner_reader, inner_id, depth + 1);
            }
            const size_t pad = (4 - (inner_bytes % 4)) % 4;
            if (pad > 0 && reader.remaining() >= pad) {
                (void)reader.read_raw(pad);
            }
        }
        return;
    }
    process_message(msg_id, reader, constructor_id, depth);
}

void TelegramClient::process_message(uint64_t msg_id, mtproto::BinaryReader& reader, uint32_t constructor_id, int depth) {
    if (depth > 8) {
        throw std::runtime_error("MTProto message nesting depth exceeded");
    }
    if (msg_id != 0) {
        unacked_msgs_.push_back(msg_id);
    }

    if (constructor_id == mtproto::tl::gzip_packed::ID) {
        try {
            mtproto::tl::gzip_packed gz;
            gz.deserialize_body(reader);
            std::vector<uint8_t> compressed(gz.packed_data.begin(), gz.packed_data.end());
            auto unpacked = crypto::gzip_decompress(compressed);
            mtproto::BinaryReader inner_reader(std::move(unpacked));
            if (inner_reader.remaining() >= 4) {
                uint32_t inner_ctor = inner_reader.read_uint32();
                process_container_or_message(msg_id, inner_reader, inner_ctor, depth + 1);
            }
        } catch (const std::exception& e) {
            log(LogLevel::Warn, std::string("Failed to unpack gzip_packed: ") + e.what());
        }
        return;
    }

    if (constructor_id == mtproto::tl::pong::ID) {
        return;
    }

    if (constructor_id == mtproto::tl::new_session_created::ID) {
        try {
            mtproto::tl::new_session_created ns;
            ns.deserialize_body(reader);
            session_->set_server_salt(static_cast<uint64_t>(ns.server_salt));
            db_.save(db_.dc_id, session_->get_auth_key(), static_cast<uint64_t>(ns.server_salt),
                     session_->get_time_offset());
        } catch (...) {
        }
        return;
    }

    if (constructor_id == mtproto::tl::future_salts::ID) {
        try {
            mtproto::tl::future_salts fs;
            fs.deserialize_body(reader);
            if (!fs.salts.empty()) {
                uint64_t new_salt = static_cast<uint64_t>(fs.salts.front().salt);
                session_->set_server_salt(new_salt);
                db_.save(db_.dc_id, session_->get_auth_key(), new_salt, session_->get_time_offset());
            }
        } catch (...) {
        }
        return;
    }

    if (constructor_id == mtproto::tl::bad_server_salt::ID) {
        mtproto::tl::bad_server_salt bs;
        bs.deserialize_body(reader);
        const uint64_t bad_id = static_cast<uint64_t>(bs.bad_msg_id);
        const uint64_t new_salt = static_cast<uint64_t>(bs.new_server_salt);

        session_->set_server_salt(new_salt);
        db_.save(db_.dc_id, session_->get_auth_key(), new_salt, session_->get_time_offset());

        auto it = pending_rpcs_.find(bad_id);
        if (it != pending_rpcs_.end()) {
            auto pending = it->second;
            pending_rpcs_.erase(it);
            if (!pending->completed) {
                if (pending->attempts < 5) {
                    ++pending->attempts;
                    boost::asio::co_spawn(
                        io_context_, retry_pending_rpc(pending, session_generation_), boost::asio::detached);
                } else {
                    pending->error = std::make_exception_ptr(
                        std::runtime_error("Exceeded retries after bad_server_salt"));
                    pending->timer.cancel();
                }
            }
        }
        return;
    }

    if (constructor_id == mtproto::tl::bad_msg_notification::ID) {
        mtproto::tl::bad_msg_notification bn;
        bn.deserialize_body(reader);
        const uint64_t bad_id = static_cast<uint64_t>(bn.bad_msg_id);

        auto it = pending_rpcs_.find(bad_id);
        if (it != pending_rpcs_.end()) {
            auto pending = it->second;
            pending_rpcs_.erase(it);
            if (!pending->completed) {
                if ((bn.error_code == 16 || bn.error_code == 17) && msg_id != 0) {
                    if (pending->attempts < 5) {
                        const int64_t server_sec = static_cast<int64_t>(msg_id >> 32);
                        const auto now_sec = std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::system_clock::now().time_since_epoch()).count();
                        const int64_t new_offset = server_sec - static_cast<int64_t>(now_sec);
                        session_->set_time_offset(new_offset);
                        db_.save(db_.dc_id, session_->get_auth_key(), session_->server_salt(), new_offset);
                        ++pending->attempts;
                        boost::asio::co_spawn(
                            io_context_, retry_pending_rpc(pending, session_generation_), boost::asio::detached);
                    } else {
                        pending->error = std::make_exception_ptr(
                            std::runtime_error("Exceeded retries after bad_msg_notification"));
                        pending->timer.cancel();
                    }
                } else {
                    pending->error = std::make_exception_ptr(
                        std::runtime_error("MTProto bad_msg_notification error code: " +
                                           std::to_string(bn.error_code)));
                    pending->timer.cancel();
                }
            }
        }
        return;
    }

    if (constructor_id == 0xf35c6d01U) { // rpc_result
        std::shared_ptr<PendingRpc> pending;
        try {
            const uint64_t req_msg_id = reader.read_uint64();
            auto it = pending_rpcs_.find(req_msg_id);
            if (it != pending_rpcs_.end()) {
                pending = it->second;
                pending_rpcs_.erase(it);
                pending->completed = true;
            }

            const uint32_t rpc_inner_id = reader.read_uint32();
            std::vector<uint8_t> result_bytes;
            if (rpc_inner_id == mtproto::tl::gzip_packed::ID) {
                auto packed = reader.read_bytes();
                result_bytes = crypto::gzip_decompress(packed);
            } else {
                auto tail = reader.read_bytes_remaining();
                result_bytes.reserve(4 + tail.size());
                const auto* id_ptr = reinterpret_cast<const uint8_t*>(&rpc_inner_id);
                result_bytes.insert(result_bytes.end(), id_ptr, id_ptr + 4);
                result_bytes.insert(result_bytes.end(), tail.begin(), tail.end());
            }

            if (pending) {
                if (result_bytes.size() >= 4) {
                    mtproto::BinaryReader rr(result_bytes);
                    if (rr.read_uint32() == mtproto::tl::rpc_error::ID) {
                        mtproto::tl::rpc_error err_obj;
                        err_obj.deserialize_body(rr);
                        pending->error = std::make_exception_ptr(
                            RpcException(err_obj.error_code, err_obj.error_message));
                    } else {
                        pending->result = std::move(result_bytes);
                    }
                } else {
                    pending->result = std::move(result_bytes);
                }
                pending->timer.cancel();
            }
        } catch (...) {
            if (pending) {
                pending->error = std::current_exception();
                pending->timer.cancel();
            }
        }
        return;
    }

    // Deserialize directly from reader by rewinding the 4-byte constructor_id (zero-copy)
    try {
        reader.seek(reader.tell() - 4);
        auto obj = api::ITLObject::deserialize(reader);
        dispatch_updates(obj);
    } catch (const std::exception&) {
        // Ignore non-API / unknown constructors cleanly
    }
}

awaitable<void> TelegramClient::keep_alive_loop(uint64_t expected_gen) {
    auto alive = alive_flag_;
    keep_alive_ticks_ = 0;

    while (*alive && is_running_ && expected_gen == session_generation_) {
        keep_alive_timer_.expires_after(std::chrono::seconds(10));
        boost::system::error_code ec;
        co_await keep_alive_timer_.async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, ec));
        if (!*alive || !is_running_ || expected_gen != session_generation_) break;

        try {
            if (!unacked_msgs_.empty() && session_) {
                auto to_ack = std::move(unacked_msgs_);
                unacked_msgs_.clear();
                co_await session_->send_msgs_ack(to_ack);
                if (!*alive || expected_gen != session_generation_) break;
            }

            ++keep_alive_ticks_;
            if (keep_alive_ticks_ >= 6 && session_) {
                keep_alive_ticks_ = 0;
                const uint64_t ping_id = crypto::random_uint64();
                co_await session_->send_ping_delay_disconnect(ping_id, 75);
                if (!*alive || expected_gen != session_generation_) break;
            }
        } catch (...) {
            // Transport disconnected; receive loop handles teardown
        }
    }
}

awaitable<void> TelegramClient::run_until_disconnected() {
    auto alive = alive_flag_;
    const uint64_t gen = session_generation_;
    if (is_running_) {
        // Another receive loop is already active for this session; wait for it to finish
        auto waiter = std::make_shared<boost::asio::steady_timer>(
            io_context_, std::chrono::hours(24 * 365));
        receive_loop_waiters_.push_back(waiter);
        while (*alive && is_running_ && gen == session_generation_) {
            boost::system::error_code ec;
            co_await waiter->async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, ec));
        }
        co_return;
    }

    is_running_ = true;
    notify_connection_state(true);
    boost::asio::co_spawn(io_context_, keep_alive_loop(gen), boost::asio::detached);

    try {
        if (session_) {
            co_await session_->send_ping_only(crypto::random_uint64());
            if (!*alive || gen != session_generation_) {
                for (const auto& w : receive_loop_waiters_) {
                    if (w) w->cancel();
                }
                receive_loop_waiters_.clear();
                co_return;
            }
        }

        while (*alive && is_running_ && gen == session_generation_ && session_) {
            auto pkt = co_await session_->receive_packet();
            if (!*alive || gen != session_generation_) break;
            mtproto::BinaryReader reader(std::move(pkt.payload));
            if (reader.remaining() < 4) continue;

            const uint32_t constructor_id = reader.read_uint32();
            process_container_or_message(pkt.msg_id, reader, constructor_id, 0);
            if (unacked_msgs_.size() >= 64 && session_) {
                auto to_ack = std::move(unacked_msgs_);
                unacked_msgs_.clear();
                co_await session_->send_msgs_ack(to_ack);
                if (!*alive || gen != session_generation_) break;
            }
        }
    } catch (...) {
        // Disconnect or EOF
    }

    if (*alive && gen == session_generation_) {
        is_running_ = false;
        keep_alive_timer_.cancel();
        transport_.disconnect();
        fail_all_pending("Connection closed");
        notify_connection_state(false);
    }
    if (*alive) {
        for (const auto& w : receive_loop_waiters_) {
            if (w) w->cancel();
        }
        receive_loop_waiters_.clear();
    }
}

awaitable<void> TelegramClient::sync_updates(bool dispatch_events) {
    if (!session_ || !transport_.is_open()) {
        co_return;
    }

    if (updates_state_.pts <= 0 || !dispatch_events) {
        api::updates_getState gs;
        auto st = co_await invoke_tl<api::updates_state>(gs);
        update_local_state(st->pts, st->qts, st->date, st->seq);
        co_return;
    }

    for (int page = 0; page < 50; ++page) {
        api::updates_getDifference req;
        req.pts = updates_state_.pts;
        req.date = updates_state_.date;
        req.qts = updates_state_.qts;

        auto diff_obj = co_await invoke_tl<api::Iupdates_Difference>(req);
        if (auto empty = std::dynamic_pointer_cast<api::updates_differenceEmpty>(diff_obj)) {
            update_local_state(0, 0, empty->date, empty->seq);
            break;
        } else if (auto too_long = std::dynamic_pointer_cast<api::updates_differenceTooLong>(diff_obj)) {
            updates_state_.pts = too_long->pts;
            db_.save_updates_state(updates_state_);
            break;
        } else if (auto slice = std::dynamic_pointer_cast<api::updates_differenceSlice>(diff_obj)) {
            cache_entities_from_object(slice);
            for (const auto& msg : slice->new_messages) {
                dispatch_message_event(msg, false);
            }
            for (const auto& upd : slice->other_updates) {
                dispatch_single_update(upd);
            }
            if (auto st = std::dynamic_pointer_cast<api::updates_state>(slice->intermediate_state)) {
                updates_state_.pts = st->pts;
                updates_state_.qts = st->qts;
                updates_state_.date = st->date;
                updates_state_.seq = st->seq;
                db_.save_updates_state(updates_state_);
            }
        } else if (auto diff = std::dynamic_pointer_cast<api::updates_difference>(diff_obj)) {
            cache_entities_from_object(diff);
            for (const auto& msg : diff->new_messages) {
                dispatch_message_event(msg, false);
            }
            for (const auto& upd : diff->other_updates) {
                dispatch_single_update(upd);
            }
            if (auto st = std::dynamic_pointer_cast<api::updates_state>(diff->state)) {
                updates_state_.pts = st->pts;
                updates_state_.qts = st->qts;
                updates_state_.date = st->date;
                updates_state_.seq = st->seq;
                db_.save_updates_state(updates_state_);
            }
            break;
        } else {
            break;
        }
    }

    if (dispatch_events && !channel_pts_.empty()) {
        auto pts_snapshot = channel_pts_;
        for (const auto& [ch_id, pts] : pts_snapshot) {
            if (pts <= 0) continue;
            auto ent = entity_cache_.get_entity(ch_id);
            if (!ent || ent->type != storage::EntityType::CHANNEL) continue;
            try {
                auto in_ch = std::make_shared<api::inputChannel>();
                in_ch->channel_id = ch_id;
                in_ch->access_hash = ent->access_hash;
                auto filter = std::make_shared<api::channelMessagesFilterEmpty>();
                api::updates_getChannelDifference creq;
                creq.channel = in_ch;
                creq.filter = filter;
                creq.pts = pts;
                creq.limit = 100;
                auto cdiff_obj = co_await invoke_tl<api::Iupdates_ChannelDifference>(creq);
                if (auto cempty = std::dynamic_pointer_cast<api::updates_channelDifferenceEmpty>(cdiff_obj)) {
                    if (cempty->pts > channel_pts_[ch_id]) {
                        channel_pts_[ch_id] = cempty->pts;
                        db_.save_channel_pt(ch_id, cempty->pts);
                    }
                } else if (auto cdiff = std::dynamic_pointer_cast<api::updates_channelDifference>(cdiff_obj)) {
                    cache_entities_from_object(cdiff);
                    for (const auto& msg : cdiff->new_messages) {
                        dispatch_message_event(msg, false);
                    }
                    for (const auto& upd : cdiff->other_updates) {
                        dispatch_single_update(upd);
                    }
                    if (cdiff->pts > channel_pts_[ch_id]) {
                        channel_pts_[ch_id] = cdiff->pts;
                        db_.save_channel_pt(ch_id, cdiff->pts);
                    }
                } else if (auto ctl = std::dynamic_pointer_cast<api::updates_channelDifferenceTooLong>(cdiff_obj)) {
                    cache_entities_from_object(ctl);
                    for (const auto& msg : ctl->messages) {
                        dispatch_message_event(msg, false);
                    }
                    if (auto dlg = std::dynamic_pointer_cast<api::dialog>(ctl->dialog)) {
                        if (dlg->pts.has_value() && *dlg->pts > channel_pts_[ch_id]) {
                            channel_pts_[ch_id] = *dlg->pts;
                            db_.save_channel_pt(ch_id, *dlg->pts);
                        }
                    }
                }
            } catch (...) {
            }
        }
    }
}

awaitable<void> TelegramClient::run_forever() {
    auto alive = alive_flag_;
    manually_disconnected_ = false;
    const int32_t initial_backoff = std::max<int32_t>(1, config_.initial_reconnect_delay_seconds);
    const int32_t max_backoff = std::max<int32_t>(initial_backoff, config_.max_reconnect_delay_seconds);
    int32_t backoff_sec = initial_backoff;
    uint32_t consecutive_failures = 0;

    while (*alive && !manually_disconnected_) {
        try {
            if (!transport_.is_open() || !session_) {
                co_await connect_internal();
                if (!*alive || manually_disconnected_) break;
                if (config_.use_pfs) {
                    co_await bind_temp_auth_key(config_.temp_key_lifetime_seconds);
                    if (!*alive || manually_disconnected_) break;
                }
            }

            backoff_sec = initial_backoff;
            consecutive_failures = 0;
            if (config_.sync_updates_on_start || config_.drop_pending_updates) {
                const bool dispatch = !config_.drop_pending_updates;
                boost::asio::co_spawn(io_context_, [this, alive, dispatch]() -> awaitable<void> {
                    try {
                        if (*alive) co_await sync_updates(dispatch);
                    } catch (const std::exception& e) {
                        if (*alive) log(LogLevel::Warn, std::string("sync_updates failed: ") + e.what());
                    }
                }, boost::asio::detached);
            }

            co_await run_until_disconnected();
        } catch (const std::exception& e) {
            if (!*alive) break;
            ++consecutive_failures;
            const LogLevel err_level = (config_.quiet_reconnect_logs && consecutive_failures > 1)
                ? LogLevel::Debug
                : LogLevel::Warn;
            log(err_level, std::string("Connection error: ") + e.what());
        }

        if (!*alive || manually_disconnected_ || !config_.auto_reconnect) {
            break;
        }

        const double clamped_jitter = std::clamp(config_.reconnect_jitter, 0.0, 0.9);
        const double unit = static_cast<double>(crypto::random_uint64() & 0xFFFFU) / 65535.0;
        const double factor = 1.0 + clamped_jitter * (2.0 * unit - 1.0);
        const int64_t delay_ms = std::max<int64_t>(
            100, static_cast<int64_t>(static_cast<double>(backoff_sec) * 1000.0 * factor));

        const LogLevel retry_level = (config_.quiet_reconnect_logs && consecutive_failures > 1)
            ? LogLevel::Debug
            : LogLevel::Info;
        log(retry_level, "Reconnecting in " + std::to_string(delay_ms) + "ms...");

        auto sleep_t = std::make_shared<boost::asio::steady_timer>(
            io_context_, std::chrono::milliseconds(delay_ms));
        active_sleep_timers_.insert(sleep_t);
        boost::system::error_code ec;
        co_await sleep_t->async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, ec));
        if (!*alive) break;
        active_sleep_timers_.erase(sleep_t);
        backoff_sec = std::min(max_backoff, backoff_sec > max_backoff / 2 ? max_backoff : backoff_sec * 2);
    }
}

awaitable<void> TelegramClient::bind_temp_auth_key(int64_t expires_after_sec) {
    if (db_.auth_key.size() < 136) {
        throw std::runtime_error("bind_temp_auth_key requires an existing permanent auth key");
    }

    const auto perm_sha1 = crypto::sha1(db_.auth_key);
    int64_t perm_auth_key_id = 0;
    std::memcpy(&perm_auth_key_id, perm_sha1.data() + 12, 8);

    auto [host, port] = get_dc_endpoint(db_.dc_id);
    net::TcpTransport temp_tr(io_context_);
    temp_tr.set_transport_mode(config_.transport_mode);
    if (config_.proxy.has_value()) {
        temp_tr.set_proxy(*config_.proxy);
    }
    co_await temp_tr.connect(host, port, config_.proxy);

    const int32_t lifetime = static_cast<int32_t>(std::max<int64_t>(60, expires_after_sec));
    auth::AuthKeyExchange ex(temp_tr, db_.dc_id);
    for (const auto& rk : config_.extra_rsa_keys) {
        ex.add_rsa_key(rk.fingerprint, rk.n, rk.e, rk.is_old);
    }
    auto temp_res = co_await ex.execute(lifetime);

    const auto temp_sha1 = crypto::sha1(temp_res.auth_key);
    int64_t temp_auth_key_id = 0;
    std::memcpy(&temp_auth_key_id, temp_sha1.data() + 12, 8);

    auto temp_session = std::make_unique<mtproto::MtprotoSession>(
        temp_tr, temp_res.auth_key, temp_res.server_salt, temp_res.time_offset);

    const int64_t nonce = static_cast<int64_t>(crypto::random_uint64());
    const auto now_sec = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const int32_t expires_at = static_cast<int32_t>(now_sec + temp_res.time_offset + lifetime);

    // bind_auth_key_inner#75a3f765
    mtproto::BinaryWriter inner_w;
    inner_w.write_uint32(0x75a3f765U);
    inner_w.write_int64(nonce);
    inner_w.write_int64(temp_auth_key_id);
    inner_w.write_int64(perm_auth_key_id);
    inner_w.write_int64(static_cast<int64_t>(temp_session->session_id()));
    inner_w.write_int32(expires_at);
    const auto inner_bytes = inner_w.release_buffer();

    mtproto::BinaryWriter pt_w;
    pt_w.write_uint64(crypto::random_uint64()); // salt
    pt_w.write_uint64(crypto::random_uint64()); // session_id
    pt_w.write_uint64(static_cast<uint64_t>((now_sec + temp_res.time_offset) << 32)); // msg_id
    pt_w.write_int32(0); // seq_no
    pt_w.write_int32(static_cast<int32_t>(inner_bytes.size()));
    pt_w.write_raw(inner_bytes);
    auto pt = pt_w.release_buffer();

    const size_t rem = pt.size() % 16;
    if (rem != 0) {
        const auto pad = crypto::random_bytes(16 - rem);
        pt.insert(pt.end(), pad.begin(), pad.end());
    }

    const auto pt_sha1 = crypto::sha1(pt);
    std::vector<uint8_t> msg_key(pt_sha1.begin() + 4, pt_sha1.begin() + 20);

    // MTProto 1.0 KDF required by auth.bindTempAuthKey encrypted_message
    auto concat = [](std::initializer_list<std::pair<const uint8_t*, size_t>> parts) {
        std::vector<uint8_t> out;
        for (const auto& p : parts) out.insert(out.end(), p.first, p.first + p.second);
        return out;
    };
    const uint8_t* ak = db_.auth_key.data();
    const uint8_t* mk = msg_key.data();
    const auto sha1_a = crypto::sha1(concat({{mk, 16}, {ak, 32}}));
    const auto sha1_b = crypto::sha1(concat({{ak + 32, 16}, {mk, 16}, {ak + 48, 16}}));
    const auto sha1_c = crypto::sha1(concat({{ak + 64, 32}, {mk, 16}}));
    const auto sha1_d = crypto::sha1(concat({{mk, 16}, {ak + 96, 32}}));

    std::vector<uint8_t> aes_key;
    aes_key.insert(aes_key.end(), sha1_a.begin(), sha1_a.begin() + 8);
    aes_key.insert(aes_key.end(), sha1_b.begin() + 8, sha1_b.begin() + 20);
    aes_key.insert(aes_key.end(), sha1_c.begin() + 4, sha1_c.begin() + 16);

    std::vector<uint8_t> aes_iv;
    aes_iv.insert(aes_iv.end(), sha1_a.begin() + 8, sha1_a.begin() + 20);
    aes_iv.insert(aes_iv.end(), sha1_b.begin(), sha1_b.begin() + 8);
    aes_iv.insert(aes_iv.end(), sha1_c.begin() + 16, sha1_c.begin() + 20);
    aes_iv.insert(aes_iv.end(), sha1_d.begin(), sha1_d.begin() + 8);

    const auto enc = crypto::aes_ige_encrypt(pt, aes_key, aes_iv);
    mtproto::BinaryWriter wire_w;
    wire_w.write_int64(perm_auth_key_id);
    wire_w.write_raw(msg_key);
    wire_w.write_raw(enc);

    api::auth_bindTempAuthKey bind_req;
    bind_req.perm_auth_key_id = perm_auth_key_id;
    bind_req.nonce = nonce;
    bind_req.expires_at = expires_at;
    bind_req.encrypted_message = wire_w.release_buffer();

    mtproto::BinaryWriter bw;
    bind_req.serialize(bw);
    bool temp_init = false;
    auto wrapped = wrap_query_raw(bw.release_buffer(), temp_init);
    (void)co_await temp_session->send_message(wrapped, true);

    while (true) {
        auto pkt = co_await temp_session->receive_packet();
        mtproto::BinaryReader rr(std::move(pkt.payload));
        if (rr.remaining() < 4) continue;
        uint32_t cid = rr.read_uint32();
        if (cid == 0xf35c6d01U) {
            (void)rr.read_uint64();
            uint32_t inner_id = rr.read_uint32();
            if (inner_id == mtproto::tl::rpc_error::ID) {
                mtproto::tl::rpc_error re;
                re.deserialize_body(rr);
                throw RpcException(re.error_code, re.error_message);
            }
            if (inner_id != 0x997275b5U) { // boolTrue
                throw std::runtime_error("auth.bindTempAuthKey returned false");
            }
            break;
        }
    }

    // Promote bound temp transport & session to active connection
    ++session_generation_;
    is_running_ = false;
    connection_initialized_ = temp_init;
    transport_ = std::move(temp_tr);
    session_ = std::make_unique<mtproto::MtprotoSession>(
        transport_, temp_res.auth_key, temp_res.server_salt, temp_res.time_offset);
    for (const auto& w : receive_loop_waiters_) {
        if (w) w->cancel();
    }
    receive_loop_waiters_.clear();
    log(LogLevel::Info, "Bound temporary PFS auth key.");
}

awaitable<std::vector<uint8_t>> TelegramClient::invoke_once(std::vector<uint8_t> payload) {
    if (!session_ || !transport_.is_open()) {
        throw std::runtime_error("TelegramClient: cannot invoke while disconnected");
    }

    auto alive = alive_flag_;
    auto pending = std::make_shared<PendingRpc>(
        io_context_, std::chrono::seconds(std::max<int32_t>(1, config_.rpc_timeout_seconds)));
    pending->payload = std::move(payload);

    auto prep = session_->prepare_message(pending->payload, true);
    pending->msg_id = prep.msg_id;
    pending_rpcs_[prep.msg_id] = pending;

    try {
        co_await transport_.send(prep.wire_packet);
    } catch (...) {
        if (*alive) {
            pending_rpcs_.erase(pending->msg_id);
            if (!is_running_ || pending_rpcs_.empty()) {
                connection_initialized_ = false;
            }
        }
        throw;
    }

    if (!*alive) {
        throw std::runtime_error("TelegramClient destroyed during invoke");
    }

    boost::system::error_code ec;
    co_await pending->timer.async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, ec));

    if (!*alive) {
        throw std::runtime_error("TelegramClient destroyed during invoke");
    }

    pending_rpcs_.erase(pending->msg_id);

    if (pending->error) {
        std::rethrow_exception(pending->error);
    }
    if (!pending->completed) {
        throw std::runtime_error("TelegramClient: RPC request timed out");
    }
    connection_initialized_ = true;
    co_return std::move(pending->result);
}

awaitable<std::vector<uint8_t>> TelegramClient::invoke(std::vector<uint8_t> payload) {
    auto alive = alive_flag_;
    while (true) {
        std::optional<int> flood_wait_sec;
        try {
            co_return co_await invoke_once(payload);
        } catch (const RpcException& e) {
            if (auto wait_s = e.flood_wait_seconds()) {
                if (*wait_s <= config_.flood_sleep_threshold) {
                    flood_wait_sec = std::max(1, *wait_s + 1);
                } else {
                    throw;
                }
            } else {
                throw;
            }
        }
        if (flood_wait_sec) {
            auto flood_timer = std::make_shared<boost::asio::steady_timer>(
                io_context_, std::chrono::seconds(*flood_wait_sec));
            active_sleep_timers_.insert(flood_timer);
            struct TimerGuard {
                std::set<std::shared_ptr<boost::asio::steady_timer>>* set_ptr;
                std::shared_ptr<boost::asio::steady_timer> timer_ptr;
                std::shared_ptr<bool> alive;
                ~TimerGuard() {
                    if (alive && *alive && set_ptr) set_ptr->erase(timer_ptr);
                }
            } guard{&active_sleep_timers_, flood_timer, alive};

            boost::system::error_code ec;
            co_await flood_timer->async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, ec));
            if (!*alive) {
                throw std::runtime_error("TelegramClient destroyed during FLOOD_WAIT sleep");
            }
            active_sleep_timers_.erase(flood_timer);
            if (!transport_.is_open() || !session_) {
                throw std::runtime_error("Disconnected during FLOOD_WAIT sleep");
            }
        }
    }
}

awaitable<std::vector<uint8_t>> TelegramClient::invoke_dc_direct(std::shared_ptr<DcClientState> state,
                                                               const std::vector<uint8_t>& payload,
                                                               bool apply_wrap) {
    if (!state || state->closed || !state->session || !state->transport.is_open()) {
        throw std::runtime_error("Secondary DC connection is closed");
    }

    auto alive = alive_flag_;
    if (state->busy) {
        auto waiter = std::make_shared<DcWaiter>(io_context_.get_executor());
        state->waiters.push_back(waiter);
        boost::system::error_code ec;
        co_await waiter->timer.async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, ec));
        if (!waiter->granted || !*alive || state->closed || !state->session || !state->transport.is_open()) {
            waiter->abandoned = true;
            throw std::runtime_error("Secondary DC waiter aborted");
        }
    } else {
        state->busy = true;
    }

    struct DcLockGuard {
        std::shared_ptr<DcClientState> st;
        ~DcLockGuard() {
            if (!st) return;
            while (!st->waiters.empty()) {
                auto next = st->waiters.front();
                st->waiters.pop_front();
                if (next && !next->abandoned) {
                    next->granted = true;
                    next->timer.cancel();
                    return;
                }
            }
            st->busy = false;
        }
    } lock_guard{state};

    using namespace boost::asio::experimental::awaitable_operators;

    while (true) {
        std::optional<int> flood_wait_sec;
        try {
            bool saw_bad_msg = false;
            for (int tries = 0; tries < 5; ++tries) {
                if (!*alive || state->closed || !state->session || !state->transport.is_open()) {
                    throw std::runtime_error("Secondary DC connection closed");
                }

                std::vector<uint8_t> wire_payload =
                    apply_wrap ? wrap_query_raw(payload, state->initialized) : payload;

                uint64_t req_id = 0;
                try {
                    req_id = co_await state->session->send_message(wire_payload, true);
                } catch (...) {
                    state->closed = true;
                    state->transport.disconnect();
                    if (*alive) dc_pool_.erase(state->dc_id);
                    throw;
                }
                if (!*alive) {
                    throw std::runtime_error("TelegramClient destroyed during invoke_dc_direct");
                }

                const auto deadline = std::chrono::steady_clock::now() +
                                      std::chrono::seconds(std::max<int32_t>(1, config_.rpc_timeout_seconds));

                while (true) {
                    boost::asio::steady_timer rpc_timer(io_context_, deadline);
                    typename decltype(state->session->receive_packet())::value_type pkt;
                    try {
                        auto raced = co_await (
                            state->session->receive_packet() ||
                            rpc_timer.async_wait(boost::asio::use_awaitable));
                        if (raced.index() == 1) {
                            state->closed = true;
                            state->transport.disconnect();
                            if (*alive) dc_pool_.erase(state->dc_id);
                            throw std::runtime_error("Secondary DC RPC timed out");
                        }
                        pkt = std::move(std::get<0>(raced));
                    } catch (const std::runtime_error&) {
                        if (!state->closed) {
                            state->closed = true;
                            state->transport.disconnect();
                            if (*alive) dc_pool_.erase(state->dc_id);
                        }
                        throw;
                    } catch (...) {
                        state->closed = true;
                        state->transport.disconnect();
                        if (*alive) dc_pool_.erase(state->dc_id);
                        throw;
                    }

                    if (!*alive) {
                        throw std::runtime_error("TelegramClient destroyed during invoke_dc_direct");
                    }

                    if (pkt.msg_id != 0) {
                        try {
                            co_await state->session->send_msgs_ack({pkt.msg_id});
                        } catch (...) {
                        }
                    }

                    std::optional<std::vector<uint8_t>> done;
                    bool retry_needed = false;

                    auto handle_item = [&](auto& self_ref, mtproto::BinaryReader& mr, uint32_t cid, int depth) -> void {
                        if (depth > 8) {
                            throw std::runtime_error("Secondary DC MTProto nesting depth exceeded");
                        }
                        if (cid == mtproto::tl::gzip_packed::ID) {
                            mtproto::tl::gzip_packed gz;
                            gz.deserialize_body(mr);
                            std::vector<uint8_t> p(gz.packed_data.begin(), gz.packed_data.end());
                            auto raw = crypto::gzip_decompress(p);
                            mtproto::BinaryReader ur(std::move(raw));
                            if (ur.remaining() >= 4) {
                                uint32_t uc = ur.read_uint32();
                                self_ref(self_ref, ur, uc, depth + 1);
                            }
                            return;
                        }
                        if (cid == 0x73f1f8dcU) {
                            const uint32_t cnt = mr.read_uint32();
                            if (cnt > 4096) {
                                throw std::runtime_error("Secondary DC msg_container count out of bounds");
                            }
                            for (uint32_t i = 0; i < cnt; ++i) {
                                (void)mr.read_uint64();
                                (void)mr.read_int32();
                                const uint32_t ib = mr.read_uint32();
                                mtproto::BinaryReader ir(mr.read_raw(ib));
                                if (ir.remaining() >= 4) {
                                    uint32_t ic = ir.read_uint32();
                                    self_ref(self_ref, ir, ic, depth + 1);
                                }
                                const size_t pad = (4 - (ib % 4)) % 4;
                                if (pad > 0 && mr.remaining() >= pad) (void)mr.read_raw(pad);
                            }
                            return;
                        }
                        if (cid == mtproto::tl::new_session_created::ID) {
                            mtproto::tl::new_session_created ns;
                            ns.deserialize_body(mr);
                            state->session->set_server_salt(static_cast<uint64_t>(ns.server_salt));
                            db_.save_dc(state->dc_id, state->session->get_auth_key(),
                                        static_cast<uint64_t>(ns.server_salt), state->session->get_time_offset());
                        } else if (cid == mtproto::tl::bad_server_salt::ID) {
                            mtproto::tl::bad_server_salt bs;
                            bs.deserialize_body(mr);
                            if (static_cast<uint64_t>(bs.bad_msg_id) == req_id) {
                                state->session->set_server_salt(static_cast<uint64_t>(bs.new_server_salt));
                                db_.save_dc(state->dc_id, state->session->get_auth_key(),
                                            static_cast<uint64_t>(bs.new_server_salt), state->session->get_time_offset());
                                retry_needed = true;
                            }
                        } else if (cid == mtproto::tl::bad_msg_notification::ID) {
                            mtproto::tl::bad_msg_notification bn;
                            bn.deserialize_body(mr);
                            if (static_cast<uint64_t>(bn.bad_msg_id) == req_id) {
                                if ((bn.error_code == 16 || bn.error_code == 17) && pkt.msg_id != 0) {
                                    const int64_t server_sec = static_cast<int64_t>(pkt.msg_id >> 32);
                                    const auto now_sec = std::chrono::duration_cast<std::chrono::seconds>(
                                        std::chrono::system_clock::now().time_since_epoch()).count();
                                    const int64_t new_offset = server_sec - static_cast<int64_t>(now_sec);
                                    state->session->set_time_offset(new_offset);
                                    db_.save_dc(state->dc_id, state->session->get_auth_key(),
                                                state->session->server_salt(), new_offset);
                                    saw_bad_msg = true;
                                    retry_needed = true;
                                } else {
                                    throw std::runtime_error(
                                        "Secondary DC bad_msg_notification error code: " +
                                        std::to_string(bn.error_code));
                                }
                            }
                        } else if (cid == 0xf35c6d01U) {
                            const uint64_t ans_id = mr.read_uint64();
                            if (ans_id == req_id) {
                                const uint32_t inner_id = mr.read_uint32();
                                if (inner_id == mtproto::tl::gzip_packed::ID) {
                                    done = crypto::gzip_decompress(mr.read_bytes());
                                } else {
                                    auto tail = mr.read_bytes_remaining();
                                    std::vector<uint8_t> rb;
                                    rb.reserve(4 + tail.size());
                                    const auto* ip = reinterpret_cast<const uint8_t*>(&inner_id);
                                    rb.insert(rb.end(), ip, ip + 4);
                                    rb.insert(rb.end(), tail.begin(), tail.end());
                                    done = std::move(rb);
                                }
                            }
                        }
                    };

                    mtproto::BinaryReader r(std::move(pkt.payload));
                    if (r.remaining() >= 4) {
                        uint32_t ctor = r.read_uint32();
                        handle_item(handle_item, r, ctor, 0);
                    }

                    if (retry_needed) break;
                    if (done.has_value()) {
                        if (done->size() >= 4) {
                            mtproto::BinaryReader cr(*done);
                            if (cr.read_uint32() == mtproto::tl::rpc_error::ID) {
                                mtproto::tl::rpc_error re;
                                re.deserialize_body(cr);
                                throw RpcException(re.error_code, re.error_message);
                            }
                        }
                        co_return *done;
                    }
                }
            }
            throw std::runtime_error(saw_bad_msg
                                         ? "Secondary DC RPC exceeded bad_msg_notification retries"
                                         : "Secondary DC RPC exceeded retries");
        } catch (const RpcException& e) {
            if (auto wait_s = e.flood_wait_seconds()) {
                if (*wait_s <= config_.flood_sleep_threshold) {
                    flood_wait_sec = std::max(1, *wait_s + 1);
                } else {
                    throw;
                }
            } else {
                throw;
            }
        }
        if (flood_wait_sec) {
            auto flood_timer = std::make_shared<boost::asio::steady_timer>(
                io_context_, std::chrono::seconds(*flood_wait_sec));
            active_sleep_timers_.insert(flood_timer);
            struct TimerGuard {
                std::set<std::shared_ptr<boost::asio::steady_timer>>* set_ptr;
                std::shared_ptr<boost::asio::steady_timer> timer_ptr;
                std::shared_ptr<bool> alive;
                ~TimerGuard() {
                    if (alive && *alive && set_ptr) set_ptr->erase(timer_ptr);
                }
            } guard{&active_sleep_timers_, flood_timer, alive};

            boost::system::error_code ec;
            co_await flood_timer->async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, ec));
            if (!*alive) {
                throw std::runtime_error("TelegramClient destroyed during FLOOD_WAIT sleep");
            }
            active_sleep_timers_.erase(flood_timer);
            if (state->closed) {
                throw std::runtime_error("Secondary DC closed during FLOOD_WAIT sleep");
            }
        }
    }
}

awaitable<std::shared_ptr<TelegramClient::DcClientState>> TelegramClient::get_or_connect_dc(int target_dc) {
    auto it = dc_pool_.find(target_dc);
    if (it != dc_pool_.end() && it->second && !it->second->closed &&
        it->second->transport.is_open() && it->second->session) {
        co_return it->second;
    }

    for (int attempt = 0; attempt < 2; ++attempt) {
        auto state = std::make_shared<DcClientState>(io_context_, target_dc, config_.proxy);
        auto [host, port] = get_dc_endpoint(target_dc);
        co_await state->transport.connect(host, port, config_.proxy);

        std::vector<uint8_t> key;
        uint64_t salt = 0;
        int64_t toffset = 0;
        bool had_key = (attempt == 0) && db_.load_dc(target_dc, key, salt, toffset) && key.size() >= 136;
        if (!had_key) {
            auth::AuthKeyExchange ex(state->transport, target_dc);
            for (const auto& rk : config_.extra_rsa_keys) {
                ex.add_rsa_key(rk.fingerprint, rk.n, rk.e, rk.is_old);
            }
            auto res = co_await ex.execute();
            key = std::move(res.auth_key);
            salt = res.server_salt;
            toffset = res.time_offset;
            db_.save_dc(target_dc, key, salt, toffset);
        }

        state->session = std::make_unique<mtproto::MtprotoSession>(state->transport, key, salt, toffset);

        api::auth_exportAuthorization exp_req;
        exp_req.dc_id = target_dc;
        mtproto::BinaryWriter ew;
        exp_req.serialize(ew);
        auto exp_resp_bytes = co_await invoke(wrap_query(ew.release_buffer()));
        mtproto::BinaryReader er(exp_resp_bytes);
        auto exported = api::auth_exportedAuthorization::deserialize(er);

        api::auth_importAuthorization imp_req;
        imp_req.id = exported->id;
        imp_req.bytes = std::move(exported->bytes);
        mtproto::BinaryWriter iw;
        imp_req.serialize(iw);

        bool retry_fresh_key = false;
        try {
            co_await invoke_dc_direct(state, iw.release_buffer(), true);
            dc_pool_[target_dc] = state;
            co_return state;
        } catch (const RpcException& e) {
            if (e.is_auth_error() && attempt == 0) {
                db_.save_dc(target_dc, {}, 0, 0);
                state->closed = true;
                state->transport.disconnect();
                retry_fresh_key = true;
            } else {
                throw;
            }
        }
        if (!retry_fresh_key) break;
    }
    throw std::runtime_error("Secondary DC authorization failed");
}

awaitable<std::vector<uint8_t>> TelegramClient::invoke_on_dc(int target_dc, std::vector<uint8_t> payload) {
    if (target_dc == 0 || target_dc == db_.dc_id) {
        co_return co_await invoke(wrap_query(std::move(payload)));
    }

    for (int auth_attempt = 0; auth_attempt < 2; ++auth_attempt) {
        auto state = co_await get_or_connect_dc(target_dc);
        try {
            co_return co_await invoke_dc_direct(state, payload, true);
        } catch (const RpcException& e) {
            if (e.is_auth_error() && auth_attempt == 0) {
                dc_pool_.erase(target_dc);
                continue;
            }
            throw;
        }
    }
    throw std::runtime_error("Secondary DC authorization failed");
}

awaitable<std::shared_ptr<api::ITLObject>> TelegramClient::invoke_generic(const api::ITLObject& req) {
    mtproto::BinaryWriter w;
    req.serialize(w);
    auto wrapped = wrap_query(w.release_buffer());
    auto resp = co_await invoke(wrapped);
    mtproto::BinaryReader r(resp);
    auto obj = api::ITLObject::deserialize(r);
    cache_entities_from_object(obj);
    co_return obj;
}

void TelegramClient::on_callback_query(std::function<void(uint64_t user_id, std::string data)> handler) {
    callback_query_handler_ = std::move(handler);
}

void TelegramClient::on_callback_query_ex(std::function<void(const CallbackQueryEvent&)> handler) {
    callback_query_ex_handler_ = std::move(handler);
}

void TelegramClient::on_new_message(std::function<void(const MessageEvent&)> handler) {
    new_message_handler_ = std::move(handler);
}

void TelegramClient::on_edit_message(std::function<void(const MessageEvent&)> handler) {
    edit_message_handler_ = std::move(handler);
}

void TelegramClient::on_inline_query(std::function<void(const InlineQueryEvent&)> handler) {
    inline_query_handler_ = std::move(handler);
}

void TelegramClient::on_update(std::function<void(const std::shared_ptr<api::IUpdate>&)> handler) {
    raw_update_handler_ = std::move(handler);
}

void TelegramClient::on_connection_state(std::function<void(bool connected)> handler) {
    connection_state_handler_ = std::move(handler);
}

void TelegramClient::notify_connection_state(bool connected) {
    if (last_notified_connected_ == connected) {
        return;
    }
    last_notified_connected_ = connected;
    if (connection_state_handler_) {
        connection_state_handler_(connected);
    }
}

bool TelegramClient::is_custom_emoji_rpc_error(const RpcException& e) {
    const std::string& msg = e.error_message();
    return msg.find("CUSTOM_EMOJI") != std::string::npos ||
           msg.find("DOCUMENT_INVALID") != std::string::npos;
}

std::vector<std::shared_ptr<api::IMessageEntity>> TelegramClient::strip_custom_emoji_entities(
    const std::vector<std::shared_ptr<api::IMessageEntity>>& entities) {
    std::vector<std::shared_ptr<api::IMessageEntity>> filtered;
    filtered.reserve(entities.size());
    for (const auto& ent : entities) {
        if (!std::dynamic_pointer_cast<api::messageEntityCustomEmoji>(ent)) {
            filtered.push_back(ent);
        }
    }
    return filtered;
}

std::shared_ptr<api::IReplyMarkup> TelegramClient::build_inline_markup(
    const std::optional<std::vector<std::vector<InlineButton>>>& keyboard) {
    if (!keyboard.has_value() || keyboard->empty()) {
        return nullptr;
    }

    auto markup = std::make_shared<api::replyInlineMarkup>();
    for (const auto& row : *keyboard) {
        auto row_ptr = std::make_shared<api::keyboardInlineButtonRow>();
        for (const auto& btn : row) {
            auto btn_ptr = std::make_shared<api::keyboardInlineButton>();
            btn_ptr->text = btn.text;

            if (btn.style != ButtonStyle::Default || btn.icon_custom_emoji_id.has_value()) {
                auto st = std::make_shared<api::keyboardButtonStyle>();
                switch (btn.style) {
                    case ButtonStyle::Primary: st->bg_primary = true; break;
                    case ButtonStyle::Danger:  st->bg_danger = true; break;
                    case ButtonStyle::Success: st->bg_success = true; break;
                    case ButtonStyle::Default: break;
                }
                st->icon = btn.icon_custom_emoji_id;
                btn_ptr->style = std::move(st);
            }

            if (!btn.url.empty()) {
                auto url_type = std::make_shared<api::inlineButtonTypeUrl>();
                url_type->url = btn.url;
                btn_ptr->type = url_type;
            } else {
                auto cb_type = std::make_shared<api::inlineButtonTypeCallback>();
                cb_type->data = std::vector<uint8_t>(btn.data.begin(), btn.data.end());
                btn_ptr->type = cb_type;
            }
            row_ptr->buttons.push_back(btn_ptr);
        }
        markup->rows.push_back(row_ptr);
    }
    return markup;
}

awaitable<std::shared_ptr<api::user>> TelegramClient::get_me() {
    api::users_getUsers req;
    req.id.push_back(std::make_shared<api::inputUserSelf>());
    mtproto::BinaryWriter w;
    req.serialize(w);
    auto resp = co_await invoke(wrap_query(w.release_buffer()));
    mtproto::BinaryReader r(resp);

    // users.getUsers returns Vector<User>
    const uint32_t magic = r.read_uint32();
    if (magic != 0x1cb5c415U) {
        throw std::runtime_error("users.getUsers: expected Vector constructor");
    }
    const int32_t count = r.read_int32();
    for (int32_t i = 0; i < count; ++i) {
        auto u = api::deserialize_as<api::IUser>(r);
        cache_user_obj(u);
        if (auto typed = std::dynamic_pointer_cast<api::user>(u)) {
            self_user_ = typed;
            co_return typed;
        }
    }
    throw std::runtime_error("users.getUsers returned empty user list");
}

awaitable<storage::EntityInfo> TelegramClient::resolve_username_async(const std::string& username) {
    std::string clean = storage::EntityCache::normalize_username(username);
    if (clean.empty()) {
        throw std::invalid_argument("Username cannot be empty");
    }

    if (auto cached = entity_cache_.get_entity_by_username(clean)) {
        co_return *cached;
    }

    api::contacts_resolveUsername req;
    req.username = clean;
    auto obj = co_await invoke_generic(req);
    auto resolved = std::dynamic_pointer_cast<api::contacts_resolvedPeer>(obj);
    if (!resolved) {
        throw std::runtime_error("contacts.resolveUsername returned unexpected type");
    }

    const int64_t id = extract_peer_id_from_tl(resolved->peer);
    if (auto cached = entity_cache_.get_entity(id)) {
        co_return *cached;
    }
    if (auto cached_by_name = entity_cache_.get_entity_by_username(clean)) {
        co_return *cached_by_name;
    }

    throw std::runtime_error("Could not resolve username: " + clean);
}

std::shared_ptr<api::IInputPeer> TelegramClient::resolve_peer(const std::string& peer) {
    if (peer == "me" || peer == "self") {
        return std::make_shared<api::inputPeerSelf>();
    }

    auto entity_opt = entity_cache_.get_entity_by_username(peer);

    if (!entity_opt) {
        std::string trimmed = peer;
        while (!trimmed.empty() && static_cast<unsigned char>(trimmed.front()) <= 32) trimmed.erase(0, 1);
        while (!trimmed.empty() && static_cast<unsigned char>(trimmed.back()) <= 32) trimmed.pop_back();
        try {
            size_t idx = 0;
            int64_t raw_id = std::stoll(trimmed, &idx);
            if (idx == trimmed.size()) {
                entity_opt = entity_cache_.get_entity(raw_id);
                if (!entity_opt && raw_id < 0) {
                    bool is_sg = false;
                    int64_t norm_id = normalize_bot_api_channel_id(raw_id, &is_sg);
                    entity_opt = entity_cache_.get_entity(norm_id);
                    if (!entity_opt) {
                        entity_opt = storage::EntityInfo{
                            norm_id,
                            0,
                            "",
                            is_sg ? storage::EntityType::CHANNEL : storage::EntityType::CHAT};
                    }
                } else if (!entity_opt) {
                    auto access_hash = entity_cache_.get_access_hash(raw_id).value_or(0);
                    auto type = entity_cache_.get_type(raw_id).value_or(storage::EntityType::USER);
                    entity_opt = storage::EntityInfo{raw_id, access_hash, "", type};
                }
            }
        } catch (...) {
        }
    }

    if (!entity_opt) {
        auto peer_id = entity_cache_.resolve_username(peer);
        if (peer_id) {
            auto access_hash = entity_cache_.get_access_hash(*peer_id).value_or(0);
            auto type = entity_cache_.get_type(*peer_id).value_or(storage::EntityType::USER);
            entity_opt = storage::EntityInfo{*peer_id, access_hash, peer, type};
        }
    }

    if (!entity_opt) {
        throw std::runtime_error("Could not resolve peer: " + peer);
    }

    if (entity_opt->type == storage::EntityType::CHANNEL) {
        auto p = std::make_shared<api::inputPeerChannel>();
        p->channel_id = entity_opt->peer_id;
        p->access_hash = entity_opt->access_hash;
        return p;
    }
    if (entity_opt->type == storage::EntityType::CHAT) {
        auto p = std::make_shared<api::inputPeerChat>();
        p->chat_id = entity_opt->peer_id;
        return p;
    }
    auto p = std::make_shared<api::inputPeerUser>();
    p->user_id = entity_opt->peer_id;
    p->access_hash = entity_opt->access_hash;
    return p;
}

std::shared_ptr<api::IInputPeer> TelegramClient::resolve_peer(int64_t peer_id) {
    return resolve_peer(std::to_string(peer_id));
}

std::shared_ptr<api::IInputPeer> TelegramClient::resolve_peer(int64_t peer_id, storage::EntityType peer_type) {
    auto entity_opt = entity_cache_.get_entity(peer_id);
    if (entity_opt) {
        if (entity_opt->type == storage::EntityType::CHANNEL) {
            auto p = std::make_shared<api::inputPeerChannel>();
            p->channel_id = entity_opt->peer_id;
            p->access_hash = entity_opt->access_hash;
            return p;
        }
        if (entity_opt->type == storage::EntityType::CHAT) {
            auto p = std::make_shared<api::inputPeerChat>();
            p->chat_id = entity_opt->peer_id;
            return p;
        }
        auto p = std::make_shared<api::inputPeerUser>();
        p->user_id = entity_opt->peer_id;
        p->access_hash = entity_opt->access_hash;
        return p;
    }

    if (peer_type == storage::EntityType::CHANNEL) {
        auto p = std::make_shared<api::inputPeerChannel>();
        p->channel_id = peer_id;
        p->access_hash = entity_cache_.get_access_hash(peer_id).value_or(0);
        return p;
    }
    if (peer_type == storage::EntityType::CHAT) {
        auto p = std::make_shared<api::inputPeerChat>();
        p->chat_id = peer_id;
        return p;
    }
    auto p = std::make_shared<api::inputPeerUser>();
    p->user_id = peer_id;
    p->access_hash = entity_cache_.get_access_hash(peer_id).value_or(0);
    return p;
}

awaitable<std::shared_ptr<api::IInputPeer>> TelegramClient::resolve_peer_async(const std::string& peer) {
    std::string username_to_resolve;
    try {
        co_return resolve_peer(peer);
    } catch (...) {
        auto parsed = parse_chat_link(peer);
        if (parsed.type == ChatLinkType::ChatId) {
            co_return resolve_peer(std::to_string(parsed.chat_id));
        } else if (parsed.type == ChatLinkType::Username && !parsed.value.empty()) {
            username_to_resolve = std::move(parsed.value);
        } else {
            throw;
        }
    }
    co_await resolve_username_async(username_to_resolve);
    co_return resolve_peer(username_to_resolve);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_message_ex(
    std::shared_ptr<api::IInputPeer> peer,
    const std::string& text,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard,
    std::optional<std::vector<std::shared_ptr<api::IMessageEntity>>> entities,
    std::optional<int32_t> reply_to_msg_id,
    bool no_webpage) {
    if (!peer) {
        throw std::invalid_argument("send_message_ex: peer cannot be null");
    }

    api::messages_sendMessage req;
    req.no_webpage = no_webpage;
    req.peer = std::move(peer);
    req.message = text;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    if (auto markup = build_inline_markup(keyboard)) {
        req.reply_markup = std::move(markup);
    }
    if (entities.has_value() && !entities->empty()) {
        req.entities = std::move(*entities);
    }
    if (reply_to_msg_id.has_value()) {
        auto rt = std::make_shared<api::inputReplyToMessage>();
        rt->reply_to_msg_id = *reply_to_msg_id;
        req.reply_to = rt;
    }

    co_return co_await invoke_tl<api::IUpdates>(req);
}

awaitable<void> TelegramClient::send_message(
    int64_t chat_id,
    const std::string& text,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    auto peer = resolve_peer(chat_id);
    co_await send_message_ex(std::move(peer), text, std::move(keyboard));
}

awaitable<void> TelegramClient::send_message(
    const std::string& peer,
    const std::string& text,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    auto input_peer = co_await resolve_peer_async(peer);
    co_await send_message_ex(std::move(input_peer), text, std::move(keyboard));
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_message(
    const std::string& peer,
    int32_t msg_id,
    const std::string& text,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    api::messages_editMessage req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.message = text;
    if (auto markup = build_inline_markup(keyboard)) {
        req.reply_markup = std::move(markup);
    }
    co_return co_await invoke_tl<api::IUpdates>(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_message(
    int64_t peer_id,
    int32_t msg_id,
    const std::string& text,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    co_return co_await edit_message(std::to_string(peer_id), msg_id, text, std::move(keyboard));
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_message_ex(
    std::shared_ptr<api::IInputPeer> peer,
    int32_t msg_id,
    const std::string& text,
    const MessageSendOptions& opts) {
    api::messages_editMessage req;
    req.peer = std::move(peer);
    req.id = msg_id;
    req.no_webpage = opts.no_webpage;
    req.invert_media = opts.invert_media;
    req.schedule_date = opts.schedule_date;
    populate_text_and_entities(text, opts, req.message, req.entities);

    if (opts.clear_markup) {
        req.reply_markup = std::make_shared<api::replyInlineMarkup>();
    } else if (auto markup = build_inline_markup(opts.keyboard)) {
        req.reply_markup = std::move(markup);
    }
    bool retry_without_emoji = false;
    try {
        co_return co_await api().messages().editMessage(req);
    } catch (const RpcException& e) {
        if (!opts.fallback_plain_on_emoji_error || !is_custom_emoji_rpc_error(e) ||
            !req.entities.has_value()) {
            throw;
        }
        retry_without_emoji = true;
    }
    if (retry_without_emoji) {
        auto stripped = strip_custom_emoji_entities(*req.entities);
        if (stripped.empty()) {
            req.entities.reset();
        } else {
            req.entities = std::move(stripped);
        }
    }
    co_return co_await api().messages().editMessage(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_message_ex(
    const std::string& peer,
    int32_t msg_id,
    const std::string& text,
    const MessageSendOptions& opts) {
    auto input_peer = co_await resolve_peer_async(peer);
    co_return co_await edit_message_ex(std::move(input_peer), msg_id, text, opts);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_message_ex(
    int64_t peer_id,
    int32_t msg_id,
    const std::string& text,
    const MessageSendOptions& opts) {
    co_return co_await edit_message_ex(std::to_string(peer_id), msg_id, text, opts);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_reply_markup(
    const std::string& peer,
    int32_t msg_id,
    std::optional<InlineKeyboard> keyboard) {
    api::messages_editMessage req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    if (auto markup = build_inline_markup(keyboard)) {
        req.reply_markup = std::move(markup);
    } else {
        req.reply_markup = std::make_shared<api::replyInlineMarkup>();
    }
    co_return co_await api().messages().editMessage(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_reply_markup(
    int64_t peer_id,
    int32_t msg_id,
    std::optional<InlineKeyboard> keyboard) {
    co_return co_await edit_reply_markup(std::to_string(peer_id), msg_id, std::move(keyboard));
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::reply(
    const MessageEvent& ev,
    const std::string& text,
    const MessageSendOptions& opts) {
    MessageSendOptions copy = opts;
    if (!copy.reply_to_msg_id.has_value() && ev.msg_id > 0) {
        copy.reply_to_msg_id = ev.msg_id;
    }
    co_return co_await send_message_ex(resolve_peer(ev.chat_id, ev.peer_type), text, copy);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::reply_to(
    const MessageEvent& ev,
    const std::string& text,
    const MessageSendOptions& opts) {
    co_return co_await reply(ev, text, opts);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_message(
    const MessageEvent& ev,
    const std::string& text,
    const MessageSendOptions& opts) {
    co_return co_await edit_message_ex(resolve_peer(ev.chat_id, ev.peer_type), ev.msg_id, text, opts);
}

awaitable<void> TelegramClient::answer_callback(
    const CallbackQueryEvent& cb,
    const std::string& text,
    bool alert,
    const std::string& url,
    int32_t cache_time) {
    co_await answer_callback_query(cb.query_id, text, alert, url, cache_time);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_message(
    const CallbackQueryEvent& cb,
    const std::string& text,
    const MessageSendOptions& opts) {
    co_return co_await edit_message_ex(resolve_peer(cb.peer_id, cb.peer_type), cb.msg_id, text, opts);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::reply_to(
    const CallbackQueryEvent& cb,
    const std::string& text,
    const MessageSendOptions& opts) {
    MessageSendOptions copy = opts;
    if (!copy.reply_to_msg_id.has_value() && cb.msg_id > 0) {
        copy.reply_to_msg_id = cb.msg_id;
    }
    co_return co_await send_message_ex(resolve_peer(cb.peer_id, cb.peer_type), text, copy);
}

awaitable<SentMessage> TelegramClient::send_text(
    const std::string& peer,
    const std::string& text,
    const MessageSendOptions& opts) {
    co_return extract_sent_message(co_await send_message_ex(peer, text, opts));
}

awaitable<SentMessage> TelegramClient::send_text(
    int64_t chat_id,
    const std::string& text,
    const MessageSendOptions& opts) {
    co_return extract_sent_message(co_await send_message_ex(chat_id, text, opts));
}

awaitable<SentMessage> TelegramClient::reply_sent(
    const MessageEvent& ev,
    const std::string& text,
    const MessageSendOptions& opts) {
    co_return extract_sent_message(co_await reply(ev, text, opts));
}

awaitable<SentMessage> TelegramClient::send_html(
    const std::string& peer,
    const std::string& html,
    const MessageSendOptions& opts) {
    MessageSendOptions html_opts = opts;
    html_opts.parse_mode = ParseMode::Html;
    co_return co_await send_text(peer, html, html_opts);
}

awaitable<SentMessage> TelegramClient::send_html(
    int64_t chat_id,
    const std::string& html,
    const MessageSendOptions& opts) {
    co_return co_await send_html(std::to_string(chat_id), html, opts);
}

awaitable<SentMessage> TelegramClient::reply_html(
    const MessageEvent& ev,
    const std::string& html,
    const MessageSendOptions& opts) {
    MessageSendOptions html_opts = opts;
    html_opts.parse_mode = ParseMode::Html;
    co_return co_await reply_sent(ev, html, html_opts);
}

awaitable<EditResult> TelegramClient::edit_html(
    const std::string& peer,
    int32_t msg_id,
    const std::string& html,
    const MessageSendOptions& opts,
    bool ignore_not_modified) {
    MessageSendOptions html_opts = opts;
    html_opts.parse_mode = ParseMode::Html;
    try {
        auto upd = co_await edit_message_ex(peer, msg_id, html, html_opts);
        co_return EditResult{EditStatus::Modified, extract_sent_message(upd)};
    } catch (const RpcException& e) {
        if (ignore_not_modified &&
            e.error_message().find("MESSAGE_NOT_MODIFIED") != std::string::npos) {
            co_return EditResult{EditStatus::NotModified, {}};
        }
        throw;
    }
}

awaitable<EditResult> TelegramClient::edit_html(
    int64_t chat_id,
    int32_t msg_id,
    const std::string& html,
    const MessageSendOptions& opts,
    bool ignore_not_modified) {
    co_return co_await edit_html(std::to_string(chat_id), msg_id, html, opts, ignore_not_modified);
}

awaitable<std::vector<SentMessage>> TelegramClient::send_long_html(
    const std::string& peer,
    const std::string& html,
    const MessageSendOptions& opts,
    int32_t max_utf16_chars) {
    const auto parsed = parse_html(html);
    auto chunks = split_parsed_text(parsed, max_utf16_chars);
    if (chunks.empty()) {
        co_return std::vector<SentMessage>{};
    }

    auto input_peer = co_await resolve_peer_async(peer);
    std::vector<SentMessage> sent;
    sent.reserve(chunks.size());

    for (size_t i = 0; i < chunks.size(); ++i) {
        MessageSendOptions chunk_opts = opts;
        chunk_opts.parse_mode = ParseMode::None;
        if (!chunks[i].entities.empty()) {
            chunk_opts.entities = std::move(chunks[i].entities);
        } else {
            chunk_opts.entities = std::nullopt;
        }
        // Attach reply target only to the first part and inline keyboard only to the final part.
        if (i > 0) {
            chunk_opts.reply_to_msg_id = std::nullopt;
            chunk_opts.top_msg_id = std::nullopt;
        }
        if (i + 1 < chunks.size()) {
            chunk_opts.keyboard = std::nullopt;
        }
        auto upd = co_await send_message_ex(input_peer, chunks[i].text, chunk_opts);
        sent.push_back(extract_sent_message(upd));
    }
    co_return sent;
}

awaitable<std::vector<SentMessage>> TelegramClient::send_long_html(
    int64_t chat_id,
    const std::string& html,
    const MessageSendOptions& opts,
    int32_t max_utf16_chars) {
    co_return co_await send_long_html(std::to_string(chat_id), html, opts, max_utf16_chars);
}

awaitable<void> TelegramClient::send_text_or_file(
    const std::string& peer,
    const std::string& html,
    const std::string& filename,
    const std::string& file_caption,
    const MessageSendOptions& opts,
    int32_t max_utf16_chars) {
    auto parsed = parse_html(html);
    if (utf16_length(parsed.text) <= max_utf16_chars) {
        MessageSendOptions chunk_opts = opts;
        chunk_opts.parse_mode = ParseMode::None;
        if (!parsed.entities.empty()) {
            chunk_opts.entities = std::move(parsed.entities);
        }
        co_await send_message_ex(peer, parsed.text, chunk_opts);
        co_return;
    }

    const std::string& payload = parsed.text.empty() ? html : parsed.text;
    std::span<const uint8_t> bytes(
        reinterpret_cast<const uint8_t*>(payload.data()), payload.size());
    co_await send_document_bytes(peer, bytes, filename, file_caption, opts);
}

awaitable<void> TelegramClient::send_text_or_file(
    int64_t chat_id,
    const std::string& html,
    const std::string& filename,
    const std::string& file_caption,
    const MessageSendOptions& opts,
    int32_t max_utf16_chars) {
    co_await send_text_or_file(
        std::to_string(chat_id), html, filename, file_caption, opts, max_utf16_chars);
}

awaitable<bool> TelegramClient::answer_inline_query(
    int64_t query_id,
    const std::vector<InlineResultArticle>& results,
    int32_t cache_time,
    bool is_personal,
    const std::string& next_offset,
    const std::string& switch_pm_text,
    const std::string& switch_pm_parameter) {
    api::messages_setInlineBotResults req;
    req.query_id = query_id;
    req.cache_time = cache_time;
    req.private_ = is_personal;
    if (!next_offset.empty()) req.next_offset = next_offset;
    if (!switch_pm_text.empty()) {
        auto sw = std::make_shared<api::inlineBotSwitchPM>();
        sw->text = switch_pm_text;
        sw->start_param = switch_pm_parameter;
        req.switch_pm = std::move(sw);
    }

    for (const auto& art : results) {
        auto res = std::make_shared<api::inputBotInlineResult>();
        res->id = art.id;
        res->type = "article";
        if (!art.title.empty()) res->title = art.title;
        if (!art.description.empty()) res->description = art.description;

        auto msg = std::make_shared<api::inputBotInlineMessageText>();
        msg->no_webpage = art.no_webpage;
        if (art.parse_mode == ParseMode::Html) {
            auto parsed = parse_html(art.message_text);
            msg->message = std::move(parsed.text);
            if (!parsed.entities.empty()) msg->entities = std::move(parsed.entities);
        } else {
            msg->message = art.message_text;
        }
        if (auto mk = build_inline_markup(art.keyboard)) {
            msg->reply_markup = std::move(mk);
        }
        res->send_message = std::move(msg);
        req.results.push_back(std::move(res));
    }

    co_return co_await api().messages().setInlineBotResults(req);
}

awaitable<std::shared_ptr<api::message>> TelegramClient::get_reply_message(const MessageEvent& ev) {
    std::optional<int32_t> target_id = ev.reply_to_msg_id;
    if (!target_id.has_value() && ev.raw && ev.raw->reply_to.has_value() && *ev.raw->reply_to) {
        if (auto rt = std::dynamic_pointer_cast<api::messageReplyHeader>(*ev.raw->reply_to)) {
            target_id = rt->reply_to_msg_id;
        }
    }
    if (!target_id.has_value()) {
        co_return nullptr;
    }
    auto input_peer = resolve_peer(ev.chat_id, ev.peer_type);

    std::shared_ptr<api::Imessages_Messages> res;
    auto id_obj = std::make_shared<api::inputMessageID>();
    id_obj->id = *target_id;

    if (auto ch = std::dynamic_pointer_cast<api::inputPeerChannel>(input_peer)) {
        api::channels_getMessages req;
        auto in_ch = std::make_shared<api::inputChannel>();
        in_ch->channel_id = ch->channel_id;
        in_ch->access_hash = ch->access_hash;
        req.channel = in_ch;
        req.id.push_back(id_obj);
        res = co_await api().channels().getMessages(req);
    } else {
        api::messages_getMessages req;
        req.id.push_back(id_obj);
        res = co_await api().messages().getMessages(req);
    }

    auto find_in = [tid = *target_id](const std::vector<std::shared_ptr<api::IMessage>>& msgs) -> std::shared_ptr<api::message> {
        for (const auto& m : msgs) {
            if (auto msg = std::dynamic_pointer_cast<api::message>(m); msg && msg->id == tid) {
                return msg;
            }
        }
        return nullptr;
    };

    if (auto mm = std::dynamic_pointer_cast<api::messages_messages>(res)) {
        co_return find_in(mm->messages);
    }
    if (auto ms = std::dynamic_pointer_cast<api::messages_messagesSlice>(res)) {
        co_return find_in(ms->messages);
    }
    if (auto cm = std::dynamic_pointer_cast<api::messages_channelMessages>(res)) {
        co_return find_in(cm->messages);
    }
    co_return nullptr;
}

awaitable<void> TelegramClient::delete_messages(
    const std::string& peer,
    const std::vector<int32_t>& msg_ids,
    bool revoke) {
    if (msg_ids.empty()) co_return;
    auto input_peer = co_await resolve_peer_async(peer);

    if (auto ch = std::dynamic_pointer_cast<api::inputPeerChannel>(input_peer)) {
        api::channels_deleteMessages req;
        auto in_ch = std::make_shared<api::inputChannel>();
        in_ch->channel_id = ch->channel_id;
        in_ch->access_hash = ch->access_hash;
        req.channel = in_ch;
        req.id = msg_ids;
        co_await invoke_generic(req);
    } else {
        api::messages_deleteMessages req;
        req.revoke = revoke;
        req.id = msg_ids;
        co_await invoke_generic(req);
    }
}

awaitable<void> TelegramClient::delete_messages(
    int64_t peer_id,
    const std::vector<int32_t>& msg_ids,
    bool revoke) {
    co_await delete_messages(std::to_string(peer_id), msg_ids, revoke);
}

awaitable<void> TelegramClient::answer_callback_query(int64_t query_id,
                                                      const std::string& text,
                                                      bool alert,
                                                      const std::string& url,
                                                      int32_t cache_time) {
    api::messages_setBotCallbackAnswer req;
    req.alert = alert;
    req.query_id = query_id;
    if (!text.empty()) req.message = text;
    if (!url.empty()) req.url = url;
    req.cache_time = cache_time;
    co_await invoke_generic(req);
}

namespace {

std::vector<std::shared_ptr<api::message>> extract_messages_from_object(
    const std::shared_ptr<api::ITLObject>& obj,
    bool filter_service_codes = true) {
    std::vector<std::shared_ptr<api::message>> result;
    auto extract_msgs = [&](const std::vector<std::shared_ptr<api::IMessage>>& vec) {
        for (const auto& m_iface : vec) {
            if (auto m = std::dynamic_pointer_cast<api::message>(m_iface)) {
                if (filter_service_codes && is_service_code_message(m)) {
                    continue;
                }
                result.push_back(m);
            }
        }
    };

    if (auto mm = std::dynamic_pointer_cast<api::messages_messages>(obj)) {
        extract_msgs(mm->messages);
    } else if (auto ms = std::dynamic_pointer_cast<api::messages_messagesSlice>(obj)) {
        extract_msgs(ms->messages);
    } else if (auto cm = std::dynamic_pointer_cast<api::messages_channelMessages>(obj)) {
        extract_msgs(cm->messages);
    }
    return result;
}

std::shared_ptr<api::ISendMessageAction> make_send_action(ChatAction action) {
    switch (action) {
        case ChatAction::Typing: return std::make_shared<api::sendMessageTypingAction>();
        case ChatAction::UploadPhoto: return std::make_shared<api::sendMessageUploadPhotoAction>();
        case ChatAction::RecordVideo: return std::make_shared<api::sendMessageRecordVideoAction>();
        case ChatAction::UploadVideo: return std::make_shared<api::sendMessageUploadVideoAction>();
        case ChatAction::RecordAudio: return std::make_shared<api::sendMessageRecordAudioAction>();
        case ChatAction::UploadAudio: return std::make_shared<api::sendMessageUploadAudioAction>();
        case ChatAction::UploadDocument: return std::make_shared<api::sendMessageUploadDocumentAction>();
        case ChatAction::Cancel: return std::make_shared<api::sendMessageCancelAction>();
    }
    return std::make_shared<api::sendMessageTypingAction>();
}

} // namespace

awaitable<std::vector<std::shared_ptr<api::message>>> TelegramClient::get_messages(
    const std::string& peer,
    int32_t limit,
    int32_t offset_id) {
    auto resolved = co_await resolve_peer_async(peer);
    if (config_.block_service_codes) {
        if (auto pu = std::dynamic_pointer_cast<api::inputPeerUser>(resolved)) {
            if (pu->user_id == kTelegramServiceUserId) {
                co_return std::vector<std::shared_ptr<api::message>>{};
            }
        }
    }
    api::messages_getHistory req;
    req.peer = std::move(resolved);
    req.limit = limit;
    req.offset_id = offset_id;

    auto obj = co_await invoke_generic(req);
    co_return extract_messages_from_object(obj, config_.block_service_codes);
}

awaitable<std::vector<std::shared_ptr<api::message>>> TelegramClient::search_messages(
    const std::string& peer,
    const std::string& query,
    int32_t limit,
    int32_t offset_id) {
    api::messages_search req;
    req.peer = co_await resolve_peer_async(peer);
    req.q = query;
    req.filter = std::make_shared<api::inputMessagesFilterEmpty>();
    req.limit = limit;
    req.offset_id = offset_id;

    auto obj = co_await invoke_generic(req);
    co_return extract_messages_from_object(obj, config_.block_service_codes);
}

awaitable<std::vector<std::shared_ptr<api::message>>> TelegramClient::search_messages(
    int64_t peer_id,
    const std::string& query,
    int32_t limit,
    int32_t offset_id) {
    co_return co_await search_messages(std::to_string(peer_id), query, limit, offset_id);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::forward_messages(
    std::shared_ptr<api::IInputPeer> to_peer,
    std::shared_ptr<api::IInputPeer> from_peer,
    const std::vector<int32_t>& msg_ids,
    bool drop_author) {
    if (!to_peer || !from_peer) {
        throw std::invalid_argument("forward_messages: peers cannot be null");
    }
    if (msg_ids.empty()) {
        throw std::invalid_argument("forward_messages: msg_ids cannot be empty");
    }

    api::messages_forwardMessages req;
    req.to_peer = std::move(to_peer);
    req.from_peer = std::move(from_peer);
    req.id = msg_ids;
    req.drop_author = drop_author;
    req.random_id.reserve(msg_ids.size());
    for (size_t i = 0; i < msg_ids.size(); ++i) {
        req.random_id.push_back(static_cast<int64_t>(crypto::random_uint64()));
    }
    co_return co_await invoke_tl<api::IUpdates>(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::forward_messages(
    const std::string& to_peer,
    const std::string& from_peer,
    const std::vector<int32_t>& msg_ids,
    bool drop_author) {
    auto dst = co_await resolve_peer_async(to_peer);
    auto src = co_await resolve_peer_async(from_peer);
    co_return co_await forward_messages(std::move(dst), std::move(src), msg_ids, drop_author);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::forward_messages(
    int64_t to_peer_id,
    int64_t from_peer_id,
    const std::vector<int32_t>& msg_ids,
    bool drop_author) {
    co_return co_await forward_messages(
        resolve_peer(to_peer_id), resolve_peer(from_peer_id), msg_ids, drop_author);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::pin_message(
    const std::string& peer,
    int32_t msg_id,
    bool silent,
    bool pm_oneside) {
    api::messages_updatePinnedMessage req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.silent = silent;
    req.pm_oneside = pm_oneside;
    req.unpin = false;
    co_return co_await invoke_tl<api::IUpdates>(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::pin_message(
    int64_t peer_id,
    int32_t msg_id,
    bool silent,
    bool pm_oneside) {
    co_return co_await pin_message(std::to_string(peer_id), msg_id, silent, pm_oneside);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::unpin_message(
    const std::string& peer,
    int32_t msg_id) {
    api::messages_updatePinnedMessage req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.unpin = true;
    co_return co_await invoke_tl<api::IUpdates>(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::unpin_message(
    int64_t peer_id,
    int32_t msg_id) {
    co_return co_await unpin_message(std::to_string(peer_id), msg_id);
}

awaitable<void> TelegramClient::mark_read(const std::string& peer, int32_t max_id) {
    auto input_peer = co_await resolve_peer_async(peer);
    if (auto pch = std::dynamic_pointer_cast<api::inputPeerChannel>(input_peer)) {
        auto ch = std::make_shared<api::inputChannel>();
        ch->channel_id = pch->channel_id;
        ch->access_hash = pch->access_hash;
        api::channels_readHistory req;
        req.channel = std::move(ch);
        req.max_id = max_id;
        co_await invoke_generic(req);
    } else {
        api::messages_readHistory req;
        req.peer = std::move(input_peer);
        req.max_id = max_id;
        co_await invoke_generic(req);
    }
}

awaitable<void> TelegramClient::mark_read(int64_t peer_id, int32_t max_id) {
    co_return co_await mark_read(std::to_string(peer_id), max_id);
}

awaitable<bool> TelegramClient::send_chat_action(const std::string& peer, ChatAction action) {
    api::messages_setTyping req;
    req.peer = co_await resolve_peer_async(peer);
    req.action = make_send_action(action);
    co_return co_await api().messages().setTyping(req);
}

awaitable<bool> TelegramClient::send_chat_action(int64_t peer_id, ChatAction action) {
    co_return co_await send_chat_action(std::to_string(peer_id), action);
}

namespace {

std::shared_ptr<api::IInputChannel> to_input_channel(const std::shared_ptr<api::IInputPeer>& peer) {
    if (auto pch = std::dynamic_pointer_cast<api::inputPeerChannel>(peer)) {
        auto ch = std::make_shared<api::inputChannel>();
        ch->channel_id = pch->channel_id;
        ch->access_hash = pch->access_hash;
        return ch;
    }
    return nullptr;
}

std::shared_ptr<api::IInputUser> to_input_user(const std::shared_ptr<api::IInputPeer>& peer) {
    if (auto pu = std::dynamic_pointer_cast<api::inputPeerUser>(peer)) {
        auto u = std::make_shared<api::inputUser>();
        u->user_id = pu->user_id;
        u->access_hash = pu->access_hash;
        return u;
    }
    if (std::dynamic_pointer_cast<api::inputPeerSelf>(peer)) {
        return std::make_shared<api::inputUserSelf>();
    }
    return nullptr;
}

} // namespace

awaitable<std::shared_ptr<api::Imessages_ChatFull>> TelegramClient::get_chat(const std::string& peer) {
    auto input_peer = co_await resolve_peer_async(peer);
    if (auto ch = to_input_channel(input_peer)) {
        api::channels_getFullChannel req;
        req.channel = std::move(ch);
        co_return co_await api().channels().getFullChannel(req);
    }
    if (auto pc = std::dynamic_pointer_cast<api::inputPeerChat>(input_peer)) {
        api::messages_getFullChat req;
        req.chat_id = pc->chat_id;
        co_return co_await api().messages().getFullChat(req);
    }
    throw std::runtime_error("get_chat: peer is not a chat or channel");
}

awaitable<std::shared_ptr<api::Imessages_ChatFull>> TelegramClient::get_chat(int64_t peer_id) {
    co_return co_await get_chat(std::to_string(peer_id));
}

awaitable<std::vector<std::shared_ptr<api::IUser>>> TelegramClient::get_participants(
    const std::string& channel_peer, int32_t limit, int32_t offset) {
    auto input_peer = co_await resolve_peer_async(channel_peer);
    auto ch = to_input_channel(input_peer);
    if (!ch) {
        throw std::runtime_error("get_participants: peer is not a channel/supergroup");
    }

    api::channels_getParticipants req;
    req.channel = std::move(ch);
    req.filter = std::make_shared<api::channelParticipantsRecent>();
    req.offset = offset;
    req.limit = limit;
    req.hash = 0;

    auto res = co_await api().channels().getParticipants(req);
    if (auto cp = std::dynamic_pointer_cast<api::channels_channelParticipants>(res)) {
        co_return cp->users;
    }
    co_return std::vector<std::shared_ptr<api::IUser>>{};
}

awaitable<std::vector<std::shared_ptr<api::IUser>>> TelegramClient::get_participants(
    int64_t channel_id, int32_t limit, int32_t offset) {
    co_return co_await get_participants(std::to_string(channel_id), limit, offset);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::create_group(
    const std::string& title, const std::vector<std::string>& user_peers) {
    api::messages_createChat req;
    req.title = title;
    for (const auto& up : user_peers) {
        auto ip = co_await resolve_peer_async(up);
        auto iu = to_input_user(ip);
        if (!iu) {
            throw std::runtime_error("create_group: peer is not a user: " + up);
        }
        req.users.push_back(std::move(iu));
    }
    auto res = co_await api().messages().createChat(req);
    if (auto inv = std::dynamic_pointer_cast<api::messages_invitedUsers>(res)) {
        co_return inv->updates;
    }
    co_return nullptr;
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::create_channel(
    const std::string& title, const std::string& about, bool megagroup) {
    api::channels_createChannel req;
    req.broadcast = !megagroup;
    req.megagroup = megagroup;
    req.title = title;
    req.about = about;
    co_return co_await api().channels().createChannel(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_chat_title(
    const std::string& peer, const std::string& title) {
    auto input_peer = co_await resolve_peer_async(peer);
    if (auto ch = to_input_channel(input_peer)) {
        api::channels_editTitle req;
        req.channel = std::move(ch);
        req.title = title;
        co_return co_await api().channels().editTitle(req);
    }
    if (auto pc = std::dynamic_pointer_cast<api::inputPeerChat>(input_peer)) {
        api::messages_editChatTitle req;
        req.chat_id = pc->chat_id;
        req.title = title;
        co_return co_await api().messages().editChatTitle(req);
    }
    throw std::runtime_error("edit_chat_title: peer is not a chat or channel");
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_chat_title(
    int64_t peer_id, const std::string& title) {
    co_return co_await edit_chat_title(std::to_string(peer_id), title);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::ban_user(
    const std::string& channel_peer, const std::string& user_peer, int32_t until_date) {
    auto ch_peer = co_await resolve_peer_async(channel_peer);
    auto ch = to_input_channel(ch_peer);
    if (!ch) throw std::runtime_error("ban_user: peer is not a channel/supergroup");

    auto rights = std::make_shared<api::chatBannedRights>();
    rights->view_messages = true;
    rights->send_messages = true;
    rights->send_media = true;
    rights->send_stickers = true;
    rights->send_gifs = true;
    rights->send_games = true;
    rights->send_inline = true;
    rights->embed_links = true;
    rights->until_date = until_date;

    api::channels_editBanned req;
    req.channel = std::move(ch);
    req.participant = co_await resolve_peer_async(user_peer);
    req.banned_rights = std::move(rights);
    co_return co_await api().channels().editBanned(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::ban_user(
    int64_t channel_id, int64_t user_id, int32_t until_date) {
    co_return co_await ban_user(std::to_string(channel_id), std::to_string(user_id), until_date);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::unban_user(
    const std::string& channel_peer, const std::string& user_peer) {
    auto ch_peer = co_await resolve_peer_async(channel_peer);
    auto ch = to_input_channel(ch_peer);
    if (!ch) throw std::runtime_error("unban_user: peer is not a channel/supergroup");

    auto rights = std::make_shared<api::chatBannedRights>();
    rights->until_date = 0;

    api::channels_editBanned req;
    req.channel = std::move(ch);
    req.participant = co_await resolve_peer_async(user_peer);
    req.banned_rights = std::move(rights);
    co_return co_await api().channels().editBanned(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::unban_user(
    int64_t channel_id, int64_t user_id) {
    co_return co_await unban_user(std::to_string(channel_id), std::to_string(user_id));
}

awaitable<std::string> TelegramClient::export_invite_link(
    const std::string& peer,
    std::optional<int32_t> expire_date,
    std::optional<int32_t> usage_limit) {
    api::messages_exportChatInvite req;
    req.peer = co_await resolve_peer_async(peer);
    req.expire_date = expire_date;
    req.usage_limit = usage_limit;
    auto res = co_await api().messages().exportChatInvite(req);
    if (auto inv = std::dynamic_pointer_cast<api::chatInviteExported>(res)) {
        co_return inv->link;
    }
    throw std::runtime_error("export_invite_link: unexpected response type");
}

awaitable<std::string> TelegramClient::export_invite_link(
    int64_t peer_id,
    std::optional<int32_t> expire_date,
    std::optional<int32_t> usage_limit) {
    co_return co_await export_invite_link(std::to_string(peer_id), expire_date, usage_limit);
}

awaitable<std::vector<std::shared_ptr<api::IUser>>> TelegramClient::get_users(
    const std::vector<std::string>& peers) {
    api::users_getUsers req;
    for (const auto& p : peers) {
        auto ip = co_await resolve_peer_async(p);
        auto iu = to_input_user(ip);
        if (!iu) throw std::runtime_error("get_users: peer is not a user: " + p);
        req.id.push_back(std::move(iu));
    }
    co_return co_await api().users().getUsers(req);
}

awaitable<std::shared_ptr<api::Iusers_UserFull>> TelegramClient::get_full_user(const std::string& peer) {
    auto ip = co_await resolve_peer_async(peer);
    auto iu = to_input_user(ip);
    if (!iu) throw std::runtime_error("get_full_user: peer is not a user");
    api::users_getFullUser req;
    req.id = std::move(iu);
    co_return co_await api().users().getFullUser(req);
}

awaitable<std::shared_ptr<api::Iusers_UserFull>> TelegramClient::get_full_user(int64_t user_id) {
    co_return co_await get_full_user(std::to_string(user_id));
}

awaitable<std::vector<std::shared_ptr<api::IUser>>> TelegramClient::get_contacts() {
    api::contacts_getContacts req;
    req.hash = 0;
    auto res = co_await api().contacts().getContacts(req);
    if (auto cs = std::dynamic_pointer_cast<api::contacts_contacts>(res)) {
        co_return cs->users;
    }
    co_return std::vector<std::shared_ptr<api::IUser>>{};
}

awaitable<bool> TelegramClient::block_user(const std::string& peer) {
    api::contacts_block req;
    req.id = co_await resolve_peer_async(peer);
    co_return co_await api().contacts().block(req);
}

awaitable<bool> TelegramClient::block_user(int64_t user_id) {
    co_return co_await block_user(std::to_string(user_id));
}

awaitable<bool> TelegramClient::unblock_user(const std::string& peer) {
    api::contacts_unblock req;
    req.id = co_await resolve_peer_async(peer);
    co_return co_await api().contacts().unblock(req);
}

awaitable<bool> TelegramClient::unblock_user(int64_t user_id) {
    co_return co_await unblock_user(std::to_string(user_id));
}

awaitable<std::shared_ptr<api::IUser>> TelegramClient::update_profile(
    std::optional<std::string> first_name,
    std::optional<std::string> last_name,
    std::optional<std::string> about) {
    api::account_updateProfile req;
    req.first_name = std::move(first_name);
    req.last_name = std::move(last_name);
    req.about = std::move(about);
    co_return co_await api().account().updateProfile(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_album(
    const std::string& peer,
    const std::vector<std::string>& file_paths,
    const std::string& caption) {
    if (file_paths.empty()) {
        throw std::invalid_argument("send_album: file_paths cannot be empty");
    }
    auto input_peer = co_await resolve_peer_async(peer);

    api::messages_sendMultiMedia req;
    req.peer = std::move(input_peer);
    for (size_t i = 0; i < file_paths.size(); ++i) {
        const auto& fp = file_paths[i];
        auto uploaded = co_await upload_file(fp);
        std::filesystem::path p(fp);
        std::string ext = p.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        std::shared_ptr<api::IInputMedia> media;
        if (ext == ".jpg" || ext == ".jpeg" || ext == ".png" || ext == ".webp") {
            auto pm = std::make_shared<api::inputMediaUploadedPhoto>();
            pm->file = uploaded;
            media = pm;
        } else {
            auto dm = std::make_shared<api::inputMediaUploadedDocument>();
            dm->file = uploaded;
            dm->mime_type = "application/octet-stream";
            auto fn_attr = std::make_shared<api::documentAttributeFilename>();
            fn_attr->file_name = p.filename().string();
            dm->attributes.push_back(fn_attr);
            media = dm;
        }

        auto item = std::make_shared<api::inputSingleMedia>();
        item->media = std::move(media);
        item->random_id = static_cast<int64_t>(crypto::random_uint64());
        if (i == 0 && !caption.empty()) {
            item->message = caption;
        }
        req.multi_media.push_back(std::move(item));
    }
    co_return co_await api().messages().sendMultiMedia(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_album(
    int64_t peer_id,
    const std::vector<std::string>& file_paths,
    const std::string& caption) {
    co_return co_await send_album(std::to_string(peer_id), file_paths, caption);
}

awaitable<void> TelegramClient::send_voice(
    const std::string& peer,
    const std::string& file_path,
    int32_t duration,
    const std::string& caption) {
    auto input_peer = co_await resolve_peer_async(peer);
    auto uploaded = co_await upload_file(file_path);

    auto audio_attr = std::make_shared<api::documentAttributeAudio>();
    audio_attr->voice = true;
    audio_attr->duration = duration;

    auto dm = std::make_shared<api::inputMediaUploadedDocument>();
    dm->file = uploaded;
    dm->mime_type = "audio/ogg";
    dm->attributes.push_back(audio_attr);

    api::messages_sendMedia req;
    req.peer = std::move(input_peer);
    req.media = std::move(dm);
    req.message = caption;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_await invoke_generic(req);
}

awaitable<void> TelegramClient::send_voice(
    int64_t peer_id,
    const std::string& file_path,
    int32_t duration,
    const std::string& caption) {
    co_return co_await send_voice(std::to_string(peer_id), file_path, duration, caption);
}

awaitable<bool> TelegramClient::download_profile_photo(
    const std::string& peer,
    const std::string& dest_path,
    bool big) {
    auto ip = co_await resolve_peer_async(peer);
    auto users = co_await get_users({peer});
    if (users.empty()) co_return false;

    auto u = std::dynamic_pointer_cast<api::user>(users[0]);
    if (!u || !u->photo.has_value()) co_return false;
    auto up = std::dynamic_pointer_cast<api::userProfilePhoto>(*u->photo);
    if (!up) co_return false;

    auto loc = std::make_shared<api::inputPeerPhotoFileLocation>();
    loc->big = big;
    loc->peer = std::move(ip);
    loc->photo_id = up->photo_id;
    co_await download_media(loc, dest_path);
    co_return true;
}

awaitable<bool> TelegramClient::download_profile_photo(
    int64_t peer_id,
    const std::string& dest_path,
    bool big) {
    co_return co_await download_profile_photo(std::to_string(peer_id), dest_path, big);
}

void TelegramClient::on_deleted_messages(
    std::function<void(const std::vector<int32_t>& msg_ids, int64_t channel_id)> handler) {
    deleted_messages_handler_ = std::move(handler);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::promote_admin(
    const std::string& channel_peer,
    const std::string& user_peer,
    const ChatAdminRights& rights_cfg,
    const std::string& rank) {
    auto ch_peer = co_await resolve_peer_async(channel_peer);
    auto ch = to_input_channel(ch_peer);
    if (!ch) throw std::runtime_error("promote_admin: peer is not a channel/supergroup");

    auto u_peer = co_await resolve_peer_async(user_peer);
    auto iu = to_input_user(u_peer);
    if (!iu) throw std::runtime_error("promote_admin: participant is not a user");

    api::channels_editAdmin req;
    req.channel = std::move(ch);
    req.user_id = std::move(iu);
    req.admin_rights = make_chat_admin_rights(rights_cfg);
    if (!rank.empty()) req.rank = rank;
    co_return co_await api().channels().editAdmin(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::promote_admin(
    int64_t channel_id, int64_t user_id, const ChatAdminRights& rights_cfg, const std::string& rank) {
    co_return co_await promote_admin(std::to_string(channel_id), std::to_string(user_id), rights_cfg, rank);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::promote_admin(
    const std::string& channel_peer,
    const std::string& user_peer,
    const std::string& rank) {
    co_return co_await promote_admin(channel_peer, user_peer, ChatAdminRights::all(), rank);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::promote_admin(
    int64_t channel_id, int64_t user_id, const std::string& rank) {
    co_return co_await promote_admin(std::to_string(channel_id), std::to_string(user_id), ChatAdminRights::all(), rank);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::demote_admin(
    const std::string& channel_peer, const std::string& user_peer) {
    auto ch_peer = co_await resolve_peer_async(channel_peer);
    auto ch = to_input_channel(ch_peer);
    if (!ch) throw std::runtime_error("demote_admin: peer is not a channel/supergroup");

    auto u_peer = co_await resolve_peer_async(user_peer);
    auto iu = to_input_user(u_peer);
    if (!iu) throw std::runtime_error("demote_admin: participant is not a user");

    api::channels_editAdmin req;
    req.channel = std::move(ch);
    req.user_id = std::move(iu);
    req.admin_rights = std::make_shared<api::chatAdminRights>();
    co_return co_await api().channels().editAdmin(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::demote_admin(
    int64_t channel_id, int64_t user_id) {
    co_return co_await demote_admin(std::to_string(channel_id), std::to_string(user_id));
}

awaitable<std::vector<std::shared_ptr<api::IUser>>> TelegramClient::get_admins(
    const std::string& channel_peer, int32_t limit) {
    auto ch_peer = co_await resolve_peer_async(channel_peer);
    auto ch = to_input_channel(ch_peer);
    if (!ch) throw std::runtime_error("get_admins: peer is not a channel/supergroup");

    api::channels_getParticipants req;
    req.channel = std::move(ch);
    req.filter = std::make_shared<api::channelParticipantsAdmins>();
    req.offset = 0;
    req.limit = limit;
    req.hash = 0;

    auto res = co_await api().channels().getParticipants(req);
    if (auto cp = std::dynamic_pointer_cast<api::channels_channelParticipants>(res)) {
        co_return cp->users;
    }
    co_return std::vector<std::shared_ptr<api::IUser>>{};
}

awaitable<std::vector<std::shared_ptr<api::IUser>>> TelegramClient::get_admins(
    int64_t channel_id, int32_t limit) {
    co_return co_await get_admins(std::to_string(channel_id), limit);
}

awaitable<bool> TelegramClient::edit_chat_about(const std::string& peer, const std::string& about) {
    api::messages_editChatAbout req;
    req.peer = co_await resolve_peer_async(peer);
    req.about = about;
    co_return co_await api().messages().editChatAbout(req);
}

awaitable<bool> TelegramClient::edit_chat_about(int64_t peer_id, const std::string& about) {
    co_return co_await edit_chat_about(std::to_string(peer_id), about);
}

awaitable<void> TelegramClient::kick_user(const std::string& chat_peer, const std::string& user_peer) {
    auto ip = co_await resolve_peer_async(chat_peer);
    if (to_input_channel(ip)) {
        (void)co_await ban_user(chat_peer, user_peer, 0);
        (void)co_await unban_user(chat_peer, user_peer);
        co_return;
    }
    if (auto pc = std::dynamic_pointer_cast<api::inputPeerChat>(ip)) {
        auto u_ip = co_await resolve_peer_async(user_peer);
        auto iu = to_input_user(u_ip);
        if (!iu) throw std::runtime_error("kick_user: participant is not a user");
        api::messages_deleteChatUser req;
        req.chat_id = pc->chat_id;
        req.user_id = std::move(iu);
        co_await api().messages().deleteChatUser(req);
        co_return;
    }
    throw std::runtime_error("kick_user: peer is not a chat or channel");
}

awaitable<void> TelegramClient::kick_user(int64_t chat_id, int64_t user_id) {
    co_return co_await kick_user(std::to_string(chat_id), std::to_string(user_id));
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::invite_to_channel(
    const std::string& channel_peer, const std::vector<std::string>& user_peers) {
    auto ch_peer = co_await resolve_peer_async(channel_peer);
    auto ch = to_input_channel(ch_peer);
    if (!ch) throw std::runtime_error("invite_to_channel: peer is not a channel/supergroup");

    api::channels_inviteToChannel req;
    req.channel = std::move(ch);
    for (const auto& up : user_peers) {
        auto u_ip = co_await resolve_peer_async(up);
        auto iu = to_input_user(u_ip);
        if (!iu) throw std::runtime_error("invite_to_channel: peer is not a user: " + up);
        req.users.push_back(std::move(iu));
    }
    auto res = co_await api().channels().inviteToChannel(req);
    if (auto inv = std::dynamic_pointer_cast<api::messages_invitedUsers>(res)) {
        co_return inv->updates;
    }
    co_return nullptr;
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::create_forum_topic(
    const std::string& channel_peer, const std::string& title, std::optional<int32_t> icon_color) {
    api::messages_createForumTopic req;
    req.peer = co_await resolve_peer_async(channel_peer);
    req.title = title;
    req.icon_color = icon_color;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_return co_await api().messages().createForumTopic(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_poll(
    const std::string& peer,
    const std::string& question,
    const std::vector<std::string>& options,
    bool anonymous,
    bool multiple_choice,
    bool quiz,
    std::optional<int32_t> correct_option) {
    if (options.size() < 2) {
        throw std::invalid_argument("send_poll: at least 2 options are required");
    }

    auto q_txt = std::make_shared<api::textWithEntities>();
    q_txt->text = question;

    auto poll_obj = std::make_shared<api::poll>();
    poll_obj->id = static_cast<int64_t>(crypto::random_uint64());
    poll_obj->public_voters = !anonymous;
    poll_obj->multiple_choice = multiple_choice;
    poll_obj->quiz = quiz;
    poll_obj->question = std::move(q_txt);

    for (size_t i = 0; i < options.size(); ++i) {
        auto ans_txt = std::make_shared<api::textWithEntities>();
        ans_txt->text = options[i];
        auto ans = std::make_shared<api::pollAnswer>();
        ans->text = std::move(ans_txt);
        ans->option = {static_cast<uint8_t>('0' + (i % 10))};
        poll_obj->answers.push_back(std::move(ans));
    }

    auto media = std::make_shared<api::inputMediaPoll>();
    media->poll = std::move(poll_obj);
    if (quiz && correct_option.has_value()) {
        media->correct_answers = std::vector<int32_t>{*correct_option};
    }

    api::messages_sendMedia req;
    req.peer = co_await resolve_peer_async(peer);
    req.media = std::move(media);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_return co_await api().messages().sendMedia(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_poll(
    int64_t peer_id,
    const std::string& question,
    const std::vector<std::string>& options,
    bool anonymous,
    bool multiple_choice,
    bool quiz,
    std::optional<int32_t> correct_option) {
    co_return co_await send_poll(
        std::to_string(peer_id), question, options, anonymous, multiple_choice, quiz, correct_option);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::vote_poll(
    const std::string& peer, int32_t msg_id, const std::vector<std::vector<uint8_t>>& options) {
    api::messages_sendVote req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.options = options;
    co_return co_await api().messages().sendVote(req);
}

awaitable<std::shared_ptr<api::message>> TelegramClient::get_message_by_id(
    const std::string& peer, int32_t msg_id) {
    auto ip = co_await resolve_peer_async(peer);
    auto in_msg = std::make_shared<api::inputMessageID>();
    in_msg->id = msg_id;

    std::shared_ptr<api::ITLObject> res;
    if (auto ch = to_input_channel(ip)) {
        api::channels_getMessages req;
        req.channel = std::move(ch);
        req.id.push_back(in_msg);
        res = co_await api().channels().getMessages(req);
    } else {
        api::messages_getMessages req;
        req.id.push_back(in_msg);
        res = co_await api().messages().getMessages(req);
    }
    auto vec = extract_messages_from_object(res);
    co_return vec.empty() ? nullptr : vec.front();
}

awaitable<std::shared_ptr<api::message>> TelegramClient::get_message_by_id(
    int64_t peer_id, int32_t msg_id) {
    co_return co_await get_message_by_id(std::to_string(peer_id), msg_id);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::reply_to(
    const std::string& peer,
    int32_t reply_to_msg_id,
    const std::string& text,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    auto ip = co_await resolve_peer_async(peer);
    co_return co_await send_message_ex(
        std::move(ip), text, std::move(keyboard), std::nullopt, reply_to_msg_id, false);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::reply_to(
    int64_t peer_id,
    int32_t reply_to_msg_id,
    const std::string& text,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    co_return co_await reply_to(std::to_string(peer_id), reply_to_msg_id, text, std::move(keyboard));
}

awaitable<std::vector<std::shared_ptr<api::IUser>>> TelegramClient::add_contact(
    const std::string& phone, const std::string& first_name, const std::string& last_name) {
    auto c = std::make_shared<api::inputPhoneContact>();
    c->client_id = static_cast<int64_t>(crypto::random_uint64());
    c->phone = phone;
    c->first_name = first_name;
    c->last_name = last_name;

    api::contacts_importContacts req;
    req.contacts.push_back(std::move(c));
    auto res = co_await api().contacts().importContacts(req);
    if (auto ic = std::dynamic_pointer_cast<api::contacts_importedContacts>(res)) {
        co_return ic->users;
    }
    co_return std::vector<std::shared_ptr<api::IUser>>{};
}

awaitable<bool> TelegramClient::delete_contacts(const std::vector<std::string>& user_peers) {
    api::contacts_deleteContacts req;
    for (const auto& p : user_peers) {
        auto ip = co_await resolve_peer_async(p);
        auto iu = to_input_user(ip);
        if (!iu) throw std::runtime_error("delete_contacts: peer is not a user: " + p);
        req.id.push_back(std::move(iu));
    }
    co_return co_await api().contacts().deleteContacts(req);
}

awaitable<bool> TelegramClient::set_online(bool online) {
    api::account_updateStatus req;
    req.offline = !online;
    co_return co_await api().account().updateStatus(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::archive_chat(const std::string& peer) {
    auto fp = std::make_shared<api::inputFolderPeer>();
    fp->peer = co_await resolve_peer_async(peer);
    fp->folder_id = 1;
    api::folders_editPeerFolders req;
    req.folder_peers.push_back(std::move(fp));
    co_return co_await api().folders().editPeerFolders(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::archive_chat(int64_t peer_id) {
    co_return co_await archive_chat(std::to_string(peer_id));
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::unarchive_chat(const std::string& peer) {
    auto fp = std::make_shared<api::inputFolderPeer>();
    fp->peer = co_await resolve_peer_async(peer);
    fp->folder_id = 0;
    api::folders_editPeerFolders req;
    req.folder_peers.push_back(std::move(fp));
    co_return co_await api().folders().editPeerFolders(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::unarchive_chat(int64_t peer_id) {
    co_return co_await unarchive_chat(std::to_string(peer_id));
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_sticker(
    const std::string& peer, const std::shared_ptr<api::IDocument>& sticker_doc) {
    auto doc = std::dynamic_pointer_cast<api::document>(sticker_doc);
    if (!doc) throw std::invalid_argument("send_sticker: invalid or null IDocument");

    auto in_doc = std::make_shared<api::inputDocument>();
    in_doc->id = doc->id;
    in_doc->access_hash = doc->access_hash;
    in_doc->file_reference = doc->file_reference;

    auto media = std::make_shared<api::inputMediaDocument>();
    media->id = std::move(in_doc);

    api::messages_sendMedia req;
    req.peer = co_await resolve_peer_async(peer);
    req.media = std::move(media);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_return co_await api().messages().sendMedia(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_sticker(
    int64_t peer_id, const std::shared_ptr<api::IDocument>& sticker_doc) {
    co_return co_await send_sticker(std::to_string(peer_id), sticker_doc);
}

awaitable<std::shared_ptr<api::Imessages_StickerSet>> TelegramClient::get_sticker_set(
    const std::string& short_name) {
    auto ss = std::make_shared<api::inputStickerSetShortName>();
    ss->short_name = short_name;
    api::messages_getStickerSet req;
    req.stickerset = std::move(ss);
    req.hash = 0;
    co_return co_await api().messages().getStickerSet(req);
}

awaitable<std::shared_ptr<api::Imessages_StickerSet>> TelegramClient::get_sticker_set_by_id(
    int64_t id, int64_t access_hash) {
    auto ss = std::make_shared<api::inputStickerSetID>();
    ss->id = id;
    ss->access_hash = access_hash;
    api::messages_getStickerSet req;
    req.stickerset = std::move(ss);
    req.hash = 0;
    co_return co_await api().messages().getStickerSet(req);
}

awaitable<std::vector<CustomEmojiInfo>> TelegramClient::get_custom_emoji_info(
    const std::vector<int64_t>& document_ids) {
    if (document_ids.empty()) {
        co_return std::vector<CustomEmojiInfo>{};
    }

    auto docs = co_await get_custom_emoji_documents(document_ids);

    std::vector<CustomEmojiInfo> out;
    out.reserve(docs.size());
    for (const auto& doc_iface : docs) {
        auto doc = std::dynamic_pointer_cast<api::document>(doc_iface);
        if (!doc) continue;

        CustomEmojiInfo info;
        info.document_id = doc->id;
        info.document = doc;
        for (const auto& attr_iface : doc->attributes) {
            if (auto ce = std::dynamic_pointer_cast<api::documentAttributeCustomEmoji>(attr_iface)) {
                info.alt = ce->alt;
                if (auto sid = std::dynamic_pointer_cast<api::inputStickerSetID>(ce->stickerset)) {
                    info.stickerset_id = sid->id;
                    info.stickerset_access_hash = sid->access_hash;
                } else if (auto ssn = std::dynamic_pointer_cast<api::inputStickerSetShortName>(ce->stickerset)) {
                    info.stickerset_short_name = ssn->short_name;
                }
                break;
            }
        }
        out.push_back(std::move(info));
    }
    co_return out;
}

awaitable<std::shared_ptr<api::Imessages_StickerSet>> TelegramClient::get_custom_emoji_pack(
    int64_t custom_emoji_id) {
    auto infos = co_await get_custom_emoji_info({custom_emoji_id});
    if (infos.empty()) {
        co_return nullptr;
    }
    const auto& info = infos.front();
    if (info.stickerset_id.has_value() && info.stickerset_access_hash.has_value()) {
        co_return co_await get_sticker_set_by_id(*info.stickerset_id, *info.stickerset_access_hash);
    }
    if (!info.stickerset_short_name.empty()) {
        co_return co_await get_sticker_set(info.stickerset_short_name);
    }
    co_return nullptr;
}

awaitable<bool> TelegramClient::save_gif(
    const std::shared_ptr<api::IDocument>& gif_doc, bool unsave) {
    auto doc = std::dynamic_pointer_cast<api::document>(gif_doc);
    if (!doc) throw std::invalid_argument("save_gif: invalid or null IDocument");

    auto in_doc = std::make_shared<api::inputDocument>();
    in_doc->id = doc->id;
    in_doc->access_hash = doc->access_hash;
    in_doc->file_reference = doc->file_reference;

    api::messages_saveGif req;
    req.id = std::move(in_doc);
    req.unsave = unsave;
    co_return co_await api().messages().saveGif(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_scheduled_message(
    const std::string& peer, const std::string& text, int32_t schedule_date) {
    api::messages_sendMessage req;
    req.peer = co_await resolve_peer_async(peer);
    req.message = text;
    req.schedule_date = schedule_date;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_return co_await api().messages().sendMessage(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_scheduled_message(
    int64_t peer_id, const std::string& text, int32_t schedule_date) {
    co_return co_await send_scheduled_message(std::to_string(peer_id), text, schedule_date);
}

awaitable<std::vector<std::shared_ptr<api::message>>> TelegramClient::get_scheduled_messages(
    const std::string& peer) {
    api::messages_getScheduledHistory req;
    req.peer = co_await resolve_peer_async(peer);
    req.hash = 0;
    auto obj = co_await api().messages().getScheduledHistory(req);
    co_return extract_messages_from_object(obj);
}

awaitable<std::vector<std::shared_ptr<api::message>>> TelegramClient::get_scheduled_messages(
    int64_t peer_id) {
    co_return co_await get_scheduled_messages(std::to_string(peer_id));
}

awaitable<bool> TelegramClient::save_draft(
    const std::string& peer, const std::string& text, std::optional<int32_t> reply_to_msg_id) {
    api::messages_saveDraft req;
    req.peer = co_await resolve_peer_async(peer);
    req.message = text;
    if (reply_to_msg_id.has_value()) {
        auto rt = std::make_shared<api::inputReplyToMessage>();
        rt->reply_to_msg_id = *reply_to_msg_id;
        req.reply_to = std::move(rt);
    }
    co_return co_await api().messages().saveDraft(req);
}

awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> TelegramClient::clear_history(
    const std::string& peer, bool just_clear, bool revoke) {
    api::messages_deleteHistory req;
    req.peer = co_await resolve_peer_async(peer);
    req.just_clear = just_clear;
    req.revoke = revoke;
    req.max_id = 0;
    co_return co_await api().messages().deleteHistory(req);
}

awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> TelegramClient::clear_history(
    int64_t peer_id, bool just_clear, bool revoke) {
    co_return co_await clear_history(std::to_string(peer_id), just_clear, revoke);
}

awaitable<std::shared_ptr<api::IChatInvite>> TelegramClient::check_invite_link(
    const std::string& link_or_hash) {
    auto parsed = parse_chat_link(link_or_hash);
    api::messages_checkChatInvite req;
    req.hash = (parsed.type == ChatLinkType::InviteHash && !parsed.value.empty())
                   ? parsed.value
                   : link_or_hash;
    co_return co_await api().messages().checkChatInvite(req);
}

awaitable<std::shared_ptr<api::Ichannels_AdminLogResults>> TelegramClient::get_admin_log(
    const std::string& channel_peer, int32_t limit, const std::string& query) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("get_admin_log: peer is not a channel/supergroup");
    api::channels_getAdminLog req;
    req.channel = std::move(ch);
    req.q = query;
    req.limit = limit;
    co_return co_await api().channels().getAdminLog(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_slow_mode(
    const std::string& channel_peer, int32_t seconds) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("toggle_slow_mode: peer is not a channel/supergroup");
    api::channels_toggleSlowMode req;
    req.channel = std::move(ch);
    req.seconds = seconds;
    co_return co_await api().channels().toggleSlowMode(req);
}

awaitable<bool> TelegramClient::edit_channel_username(
    const std::string& channel_peer, const std::string& username) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("edit_channel_username: peer is not a channel/supergroup");
    api::channels_updateUsername req;
    req.channel = std::move(ch);
    req.username = username;
    co_return co_await api().channels().updateUsername(req);
}

awaitable<std::shared_ptr<api::Istories_PeerStories>> TelegramClient::get_peer_stories(
    const std::string& peer) {
    api::stories_getPeerStories req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().stories().getPeerStories(req);
}

awaitable<std::shared_ptr<api::Iaccount_Authorizations>> TelegramClient::get_active_sessions() {
    api::account_getAuthorizations req;
    co_return co_await api().account().getAuthorizations(req);
}

awaitable<bool> TelegramClient::reset_other_sessions() {
    api::auth_resetAuthorizations req;
    co_return co_await api().auth().resetAuthorizations(req);
}

awaitable<std::shared_ptr<api::Iauth_LoggedOut>> TelegramClient::logout() {
    api::auth_logOut req;
    co_return co_await api().auth().logOut(req);
}

awaitable<std::shared_ptr<api::Imessages_BotResults>> TelegramClient::get_inline_bot_results(
    const std::string& bot_peer,
    const std::string& chat_peer,
    const std::string& query,
    const std::string& offset) {
    auto iu = to_input_user(co_await resolve_peer_async(bot_peer));
    if (!iu) throw std::runtime_error("get_inline_bot_results: bot_peer is not a user/bot");
    api::messages_getInlineBotResults req;
    req.bot = std::move(iu);
    req.peer = co_await resolve_peer_async(chat_peer);
    req.query = query;
    req.offset = offset;
    co_return co_await api().messages().getInlineBotResults(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_inline_bot_result(
    const std::string& peer, int64_t query_id, const std::string& id) {
    api::messages_sendInlineBotResult req;
    req.peer = co_await resolve_peer_async(peer);
    req.query_id = query_id;
    req.id = id;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_return co_await api().messages().sendInlineBotResult(req);
}

awaitable<bool> TelegramClient::set_bot_commands(
    const std::vector<std::pair<std::string, std::string>>& commands,
    std::shared_ptr<api::IBotCommandScope> scope,
    const std::string& lang_code) {
    api::bots_setBotCommands req;
    req.scope = scope ? std::move(scope) : std::make_shared<api::botCommandScopeDefault>();
    req.lang_code = lang_code;
    for (const auto& [cmd, desc] : commands) {
        auto bc = std::make_shared<api::botCommand>();
        bc->command = cmd;
        bc->description = desc;
        req.commands.push_back(std::move(bc));
    }
    co_return co_await api().bots().setBotCommands(req);
}

awaitable<bool> TelegramClient::set_bot_commands_for_peer(
    const std::string& peer,
    const std::vector<std::pair<std::string, std::string>>& commands,
    const std::string& lang_code,
    bool admins_only) {
    auto input_peer = co_await resolve_peer_async(peer);
    std::shared_ptr<api::IBotCommandScope> scope;
    if (admins_only) {
        auto s = std::make_shared<api::botCommandScopePeerAdmins>();
        s->peer = std::move(input_peer);
        scope = std::move(s);
    } else {
        auto s = std::make_shared<api::botCommandScopePeer>();
        s->peer = std::move(input_peer);
        scope = std::move(s);
    }
    co_return co_await set_bot_commands(commands, std::move(scope), lang_code);
}

awaitable<bool> TelegramClient::set_bot_commands_for_peer(
    int64_t chat_id,
    const std::vector<std::pair<std::string, std::string>>& commands,
    const std::string& lang_code,
    bool admins_only) {
    co_return co_await set_bot_commands_for_peer(
        std::to_string(chat_id), commands, lang_code, admins_only);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::reply_to(
    const MessageEvent& ev,
    const std::string& text,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    MessageSendOptions opts;
    opts.reply_to_msg_id = ev.msg_id;
    opts.keyboard = std::move(keyboard);
    co_return co_await send_message_ex(resolve_peer(ev.chat_id, ev.peer_type), text, opts);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_message(
    const MessageEvent& ev,
    const std::string& text,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    MessageSendOptions opts;
    opts.keyboard = std::move(keyboard);
    co_return co_await edit_message_ex(resolve_peer(ev.chat_id, ev.peer_type), ev.msg_id, text, opts);
}

awaitable<void> TelegramClient::delete_message(const MessageEvent& ev, bool revoke) {
    co_await delete_messages(event_peer_string(ev.chat_id, ev.peer_type), {ev.msg_id}, revoke);
}

awaitable<std::shared_ptr<api::Imessages_Dialogs>> TelegramClient::get_dialogs(int32_t limit, int32_t offset_date) {
    api::messages_getDialogs req;
    req.offset_date = offset_date;
    req.offset_peer = std::make_shared<api::inputPeerEmpty>();
    req.limit = limit;
    co_return co_await invoke_tl<api::Imessages_Dialogs>(req);
}

awaitable<void> TelegramClient::send_reaction(std::string peer, int msg_id, std::string emoticon) {
    auto input_peer = co_await resolve_peer_async(peer);

    api::messages_sendReaction req;
    req.peer = std::move(input_peer);
    req.msg_id = msg_id;

    if (!emoticon.empty()) {
        auto emoji = std::make_shared<api::reactionEmoji>();
        emoji->emoticon = std::move(emoticon);
        req.reaction = std::vector<std::shared_ptr<api::IReaction>>{emoji};
    }

    co_await invoke_generic(req);
}

awaitable<void> TelegramClient::send_reaction(int64_t peer_id, int msg_id, std::string emoticon) {
    co_await send_reaction(std::to_string(peer_id), msg_id, std::move(emoticon));
}

awaitable<void> TelegramClient::join_chat(std::string link) {
    auto parsed = parse_chat_link(link);
    if (parsed.value.empty() && parsed.chat_id == 0) {
        throw std::invalid_argument("Invalid chat link: " + link);
    }

    if (parsed.type == ChatLinkType::InviteHash) {
        api::messages_importChatInvite req;
        req.hash = parsed.value;
        co_await invoke_generic(req);
        co_return;
    }

    if (parsed.type == ChatLinkType::ChatId) {
        co_await join_chat(parsed.chat_id);
        co_return;
    }

    auto entity = co_await resolve_username_async(parsed.value);
    auto in_channel = std::make_shared<api::inputChannel>();
    in_channel->channel_id = entity.peer_id;
    in_channel->access_hash = entity.access_hash;

    api::channels_joinChannel join_req;
    join_req.channel = in_channel;
    co_await invoke_generic(join_req);
}

awaitable<void> TelegramClient::join_chat(int64_t chat_id) {
    const int64_t actual_id = normalize_bot_api_channel_id(chat_id);
    const int64_t access_hash = entity_cache_.get_access_hash(actual_id)
                                    .value_or(entity_cache_.get_access_hash(chat_id).value_or(0));

    auto in_channel = std::make_shared<api::inputChannel>();
    in_channel->channel_id = actual_id;
    in_channel->access_hash = access_hash;

    api::channels_joinChannel join_req;
    join_req.channel = in_channel;
    co_await invoke_generic(join_req);
}

awaitable<void> TelegramClient::leave_chat(std::string link) {
    auto parsed = parse_chat_link(link);
    if (parsed.value.empty() && parsed.chat_id == 0) {
        throw std::invalid_argument("Invalid chat link: " + link);
    }

    if (parsed.type == ChatLinkType::InviteHash) {
        api::messages_checkChatInvite check_req;
        check_req.hash = parsed.value;
        auto obj = co_await invoke_generic(check_req);
        if (auto already = std::dynamic_pointer_cast<api::chatInviteAlready>(obj)) {
            if (auto ch = std::dynamic_pointer_cast<api::channel>(already->chat)) {
                co_await leave_channel_internal(ch->id, ch->access_hash.value_or(0));
            } else if (auto cf = std::dynamic_pointer_cast<api::channelForbidden>(already->chat)) {
                co_await leave_channel_internal(cf->id, cf->access_hash);
            } else if (auto c = std::dynamic_pointer_cast<api::chat>(already->chat)) {
                co_await delete_chat_user_internal(c->id);
            }
        }
        co_return;
    }

    if (parsed.type == ChatLinkType::ChatId) {
        co_await leave_chat(parsed.chat_id);
        co_return;
    }

    auto entity = co_await resolve_username_async(parsed.value);
    if (entity.type == storage::EntityType::CHAT) {
        co_await delete_chat_user_internal(entity.peer_id);
    } else {
        co_await leave_channel_internal(entity.peer_id, entity.access_hash);
    }
}

awaitable<void> TelegramClient::leave_chat(int64_t chat_id) {
    bool is_supergroup = false;
    const int64_t actual_id = normalize_bot_api_channel_id(chat_id, &is_supergroup);

    auto type_opt = entity_cache_.get_type(actual_id);
    if (!type_opt.has_value() && chat_id != actual_id) {
        type_opt = entity_cache_.get_type(chat_id);
    }

    if (type_opt.has_value() && *type_opt == storage::EntityType::CHAT && !is_supergroup) {
        co_await delete_chat_user_internal(actual_id);
    } else {
        const int64_t access_hash = entity_cache_.get_access_hash(actual_id)
                                        .value_or(entity_cache_.get_access_hash(chat_id).value_or(0));
        co_await leave_channel_internal(actual_id, access_hash);
    }
}

awaitable<void> TelegramClient::leave_channel_internal(int64_t channel_id, int64_t access_hash) {
    auto in_channel = std::make_shared<api::inputChannel>();
    in_channel->channel_id = channel_id;
    in_channel->access_hash = access_hash;

    api::channels_leaveChannel req;
    req.channel = in_channel;
    co_await invoke_generic(req);
}

awaitable<void> TelegramClient::delete_chat_user_internal(int64_t chat_id) {
    api::messages_deleteChatUser req;
    req.chat_id = chat_id;
    req.user_id = std::make_shared<api::inputUserSelf>();
    co_await invoke_generic(req);
}

// --- Media forwarding helpers ---

media::FileManager TelegramClient::file_manager() {
    return media::FileManager(*this);
}

awaitable<std::shared_ptr<api::IInputFile>> TelegramClient::upload_file(const std::string& file_path) {
    media::FileManager fm(*this);
    co_return co_await fm.upload_file(file_path);
}

awaitable<void> TelegramClient::send_file(
    std::shared_ptr<api::IInputPeer> input_peer,
    const std::string& file_path,
    const std::string& caption,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard,
    bool as_photo) {
    if (!input_peer) {
        throw std::runtime_error("send_file: input_peer cannot be null");
    }

    std::filesystem::path p(file_path);
    if (!std::filesystem::exists(p)) {
        throw std::runtime_error("File not found: " + file_path);
    }

    media::FileManager fm(*this);
    auto uploaded_file = co_await fm.upload_file(file_path);
    if (!uploaded_file) {
        throw std::runtime_error("Failed to upload file: " + file_path);
    }

    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    std::string mime_type = "application/octet-stream";
    if (ext == ".jpg" || ext == ".jpeg") mime_type = "image/jpeg";
    else if (ext == ".png") mime_type = "image/png";
    else if (ext == ".gif") mime_type = "image/gif";
    else if (ext == ".webp") mime_type = "image/webp";
    else if (ext == ".mp4") mime_type = "video/mp4";
    else if (ext == ".mp3") mime_type = "audio/mpeg";
    else if (ext == ".ogg") mime_type = "audio/ogg";
    else if (ext == ".pdf") mime_type = "application/pdf";
    else if (ext == ".txt") mime_type = "text/plain";
    else if (ext == ".json") mime_type = "application/json";
    else if (ext == ".zip") mime_type = "application/zip";

    std::shared_ptr<api::IInputMedia> input_media;
    if (as_photo) {
        auto photo_media = std::make_shared<api::inputMediaUploadedPhoto>();
        photo_media->file = uploaded_file;
        input_media = photo_media;
    } else {
        auto doc_media = std::make_shared<api::inputMediaUploadedDocument>();
        doc_media->file = uploaded_file;
        doc_media->mime_type = mime_type;
        auto fn_attr = std::make_shared<api::documentAttributeFilename>();
        fn_attr->file_name = p.filename().string();
        doc_media->attributes.push_back(fn_attr);
        input_media = doc_media;
    }

    api::messages_sendMedia req;
    req.peer = std::move(input_peer);
    req.media = std::move(input_media);
    req.message = caption;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    if (auto markup = build_inline_markup(keyboard)) {
        req.reply_markup = std::move(markup);
    }

    co_await invoke_generic(req);
}

awaitable<void> TelegramClient::send_file(
    const std::string& peer,
    const std::string& file_path,
    const std::string& caption,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard,
    bool as_photo) {
    auto input_peer = co_await resolve_peer_async(peer);
    co_await send_file(std::move(input_peer), file_path, caption, std::move(keyboard), as_photo);
}

awaitable<void> TelegramClient::send_file(
    int64_t peer_id,
    const std::string& file_path,
    const std::string& caption,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard,
    bool as_photo) {
    co_await send_file(std::to_string(peer_id), file_path, caption, std::move(keyboard), as_photo);
}

awaitable<void> TelegramClient::send_file(
    const std::string& peer,
    const std::string& file_path,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    co_await send_file(peer, file_path, "", std::move(keyboard), false);
}

awaitable<void> TelegramClient::send_file(
    int64_t peer_id,
    const std::string& file_path,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    co_await send_file(std::to_string(peer_id), file_path, "", std::move(keyboard), false);
}

awaitable<void> TelegramClient::send_file(const std::string& peer, const std::string& file_path, bool as_photo) {
    co_await send_file(peer, file_path, "", std::nullopt, as_photo);
}

awaitable<void> TelegramClient::send_file(int64_t peer_id, const std::string& file_path, bool as_photo) {
    co_await send_file(std::to_string(peer_id), file_path, "", std::nullopt, as_photo);
}

awaitable<void> TelegramClient::send_file(
    const std::string& peer, const std::string& file_path, const std::string& caption, bool as_photo) {
    co_await send_file(peer, file_path, caption, std::nullopt, as_photo);
}

awaitable<void> TelegramClient::send_file(
    int64_t peer_id, const std::string& file_path, const std::string& caption, bool as_photo) {
    co_await send_file(std::to_string(peer_id), file_path, caption, std::nullopt, as_photo);
}

awaitable<void> TelegramClient::download_media(
    std::shared_ptr<api::IInputFileLocation> loc, const std::string& dest_path) {
    if (!loc) {
        throw std::runtime_error("download_media: InputFileLocation cannot be null");
    }
    std::string path = dest_path.empty() ? "downloaded_file" : dest_path;
    std::filesystem::path p(path);
    if (p.has_parent_path() && !std::filesystem::exists(p.parent_path())) {
        std::filesystem::create_directories(p.parent_path());
    }
    media::FileManager fm(*this);
    co_await fm.download_file(std::move(loc), path);
}

awaitable<void> TelegramClient::download_media(
    std::shared_ptr<api::IDocument> doc, const std::string& dest_path) {
    if (!doc) throw std::runtime_error("download_media: document is null");
    auto d = std::dynamic_pointer_cast<api::document>(doc);
    if (!d) throw std::runtime_error("download_media: unsupported IDocument type");

    std::string path = dest_path;
    if (path.empty()) {
        for (const auto& attr : d->attributes) {
            if (auto fn = std::dynamic_pointer_cast<api::documentAttributeFilename>(attr)) {
                const std::string base = std::filesystem::path(fn->file_name).filename().string();
                if (!base.empty() && base != "." && base != "..") {
                    path = base;
                }
                break;
            }
        }
        if (path.empty()) path = "document_" + std::to_string(d->id);
    }

    auto loc = std::make_shared<api::inputDocumentFileLocation>();
    loc->id = d->id;
    loc->access_hash = d->access_hash;
    loc->file_reference = d->file_reference;
    loc->thumb_size = "";
    co_await download_media(loc, path);
}

awaitable<void> TelegramClient::download_media(
    std::shared_ptr<api::IPhoto> photo, const std::string& dest_path) {
    if (!photo) throw std::runtime_error("download_media: photo is null");
    auto p = std::dynamic_pointer_cast<api::photo>(photo);
    if (!p) throw std::runtime_error("download_media: unsupported IPhoto type");

    std::string path = dest_path.empty() ? ("photo_" + std::to_string(p->id) + ".jpg") : dest_path;
    std::string thumb_size;
    for (const auto& sz : p->sizes) {
        if (auto ps = std::dynamic_pointer_cast<api::photoSize>(sz)) {
            thumb_size = ps->type;
        } else if (auto ps_prog = std::dynamic_pointer_cast<api::photoSizeProgressive>(sz)) {
            thumb_size = ps_prog->type;
        }
    }

    auto loc = std::make_shared<api::inputPhotoFileLocation>();
    loc->id = p->id;
    loc->access_hash = p->access_hash;
    loc->file_reference = p->file_reference;
    loc->thumb_size = thumb_size;
    co_await download_media(loc, path);
}

awaitable<void> TelegramClient::download_media(
    std::shared_ptr<api::IMessageMedia> media, const std::string& dest_path) {
    if (!media) throw std::runtime_error("download_media: media is null");
    if (auto doc_media = std::dynamic_pointer_cast<api::messageMediaDocument>(media)) {
        if (doc_media->document.has_value() && *doc_media->document) {
            co_await download_media(*doc_media->document, dest_path);
            co_return;
        }
        throw std::runtime_error("download_media: messageMediaDocument has no document");
    }
    if (auto photo_media = std::dynamic_pointer_cast<api::messageMediaPhoto>(media)) {
        if (photo_media->photo.has_value() && *photo_media->photo) {
            co_await download_media(*photo_media->photo, dest_path);
            co_return;
        }
        throw std::runtime_error("download_media: messageMediaPhoto has no photo");
    }
    throw std::runtime_error("download_media: unsupported IMessageMedia type");
}

awaitable<void> TelegramClient::download_media(const api::message& msg, const std::string& dest_path) {
    if (msg.media.has_value() && *msg.media) {
        co_await download_media(*msg.media, dest_path);
        co_return;
    }
    throw std::runtime_error("download_media: message does not contain media");
}

awaitable<void> TelegramClient::download_media(std::shared_ptr<api::IMessage> msg, const std::string& dest_path) {
    if (auto m = std::dynamic_pointer_cast<api::message>(msg)) {
        co_await download_media(*m, dest_path);
        co_return;
    }
    throw std::runtime_error("download_media: unsupported or null IMessage");
}

awaitable<void> TelegramClient::download_file(
    std::shared_ptr<api::IInputFileLocation> loc, const std::string& dest_path) {
    co_await download_media(std::move(loc), dest_path);
}

// --- Account, Privacy, Photos, Extended Messages, Channels & Contacts ---

awaitable<std::shared_ptr<api::IUser>> TelegramClient::update_username(const std::string& username) {
    api::account_updateUsername req;
    req.username = username;
    co_return co_await api().account().updateUsername(req);
}

awaitable<bool> TelegramClient::check_username(const std::string& username) {
    api::account_checkUsername req;
    req.username = username;
    co_return co_await api().account().checkUsername(req);
}

awaitable<std::shared_ptr<api::Iaccount_PrivacyRules>> TelegramClient::get_privacy(
    std::shared_ptr<api::IInputPrivacyKey> key) {
    api::account_getPrivacy req;
    req.key = std::move(key);
    co_return co_await api().account().getPrivacy(req);
}

awaitable<std::shared_ptr<api::Iaccount_PrivacyRules>> TelegramClient::set_privacy(
    std::shared_ptr<api::IInputPrivacyKey> key,
    std::vector<std::shared_ptr<api::IInputPrivacyRule>> rules) {
    api::account_setPrivacy req;
    req.key = std::move(key);
    req.rules = std::move(rules);
    co_return co_await api().account().setPrivacy(req);
}

awaitable<bool> TelegramClient::update_notify_settings(
    const std::string& peer, std::optional<int32_t> mute_until, std::optional<bool> silent) {
    auto np = std::make_shared<api::inputNotifyPeer>();
    np->peer = co_await resolve_peer_async(peer);
    auto settings = std::make_shared<api::inputPeerNotifySettings>();
    settings->mute_until = mute_until;
    settings->silent = silent;

    api::account_updateNotifySettings req;
    req.peer = std::move(np);
    req.settings = std::move(settings);
    co_return co_await api().account().updateNotifySettings(req);
}

awaitable<bool> TelegramClient::mute_chat(const std::string& peer, int32_t mute_until) {
    co_return co_await update_notify_settings(peer, mute_until, true);
}

awaitable<bool> TelegramClient::unmute_chat(const std::string& peer) {
    co_return co_await update_notify_settings(peer, 0, false);
}

awaitable<std::shared_ptr<api::IPeerNotifySettings>> TelegramClient::get_notify_settings(
    const std::string& peer) {
    auto np = std::make_shared<api::inputNotifyPeer>();
    np->peer = co_await resolve_peer_async(peer);
    api::account_getNotifySettings req;
    req.peer = std::move(np);
    co_return co_await api().account().getNotifySettings(req);
}

awaitable<bool> TelegramClient::reset_notify_settings() {
    api::account_resetNotifySettings req;
    co_return co_await api().account().resetNotifySettings(req);
}

awaitable<int32_t> TelegramClient::get_account_ttl() {
    api::account_getAccountTTL req;
    auto res = co_await api().account().getAccountTTL(req);
    if (auto ttl = std::dynamic_pointer_cast<api::accountDaysTTL>(res)) {
        co_return ttl->days;
    }
    co_return 0;
}

awaitable<bool> TelegramClient::set_account_ttl(int32_t days) {
    auto ttl = std::make_shared<api::accountDaysTTL>();
    ttl->days = days;
    api::account_setAccountTTL req;
    req.ttl = std::move(ttl);
    co_return co_await api().account().setAccountTTL(req);
}

awaitable<std::shared_ptr<api::Iauth_LoginToken>> TelegramClient::export_login_token(
    const std::vector<int64_t>& except_ids) {
    api::auth_exportLoginToken req;
    req.api_id = config_.api_id;
    req.api_hash = config_.api_hash;
    req.except_ids = except_ids;
    co_return co_await api().auth().exportLoginToken(req);
}

awaitable<std::shared_ptr<api::IAuthorization>> TelegramClient::accept_login_token(
    const std::vector<uint8_t>& token) {
    api::auth_acceptLoginToken req;
    req.token = token;
    co_return co_await api().auth().acceptLoginToken(req);
}

awaitable<std::shared_ptr<api::Iphotos_Photo>> TelegramClient::upload_profile_photo(
    const std::string& file_path) {
    api::photos_uploadProfilePhoto req;
    req.file = co_await upload_file(file_path);
    co_return co_await api().photos().uploadProfilePhoto(req);
}

awaitable<std::vector<int64_t>> TelegramClient::delete_profile_photos(
    const std::vector<std::shared_ptr<api::IInputPhoto>>& photos) {
    api::photos_deletePhotos req;
    req.id = photos;
    co_return co_await api().photos().deletePhotos(req);
}

awaitable<std::shared_ptr<api::Iphotos_Photos>> TelegramClient::get_user_photos(
    const std::string& user_peer, int32_t limit, int32_t offset) {
    auto iu = to_input_user(co_await resolve_peer_async(user_peer));
    if (!iu) throw std::runtime_error("get_user_photos: peer is not a user");
    api::photos_getUserPhotos req;
    req.user_id = std::move(iu);
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().photos().getUserPhotos(req);
}

awaitable<std::vector<std::shared_ptr<api::message>>> TelegramClient::search_global(
    const std::string& query, int32_t limit, int32_t offset_id) {
    api::messages_searchGlobal req;
    req.q = query;
    req.filter = std::make_shared<api::inputMessagesFilterEmpty>();
    req.offset_peer = std::make_shared<api::inputPeerEmpty>();
    req.offset_id = offset_id;
    req.limit = limit;
    auto obj = co_await api().messages().searchGlobal(req);
    co_return extract_messages_from_object(obj);
}

awaitable<std::vector<std::shared_ptr<api::message>>> TelegramClient::get_replies(
    const std::string& peer, int32_t msg_id, int32_t limit, int32_t offset_id) {
    api::messages_getReplies req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.offset_id = offset_id;
    req.limit = limit;
    auto obj = co_await api().messages().getReplies(req);
    co_return extract_messages_from_object(obj);
}

awaitable<std::shared_ptr<api::Imessages_DiscussionMessage>> TelegramClient::get_discussion_message(
    const std::string& peer, int32_t msg_id) {
    api::messages_getDiscussionMessage req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    co_return co_await api().messages().getDiscussionMessage(req);
}

awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> TelegramClient::read_mentions(
    const std::string& peer, std::optional<int32_t> top_msg_id) {
    api::messages_readMentions req;
    req.peer = co_await resolve_peer_async(peer);
    req.top_msg_id = top_msg_id;
    co_return co_await api().messages().readMentions(req);
}

awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> TelegramClient::read_reactions(
    const std::string& peer, std::optional<int32_t> top_msg_id) {
    api::messages_readReactions req;
    req.peer = co_await resolve_peer_async(peer);
    req.top_msg_id = top_msg_id;
    co_return co_await api().messages().readReactions(req);
}

awaitable<bool> TelegramClient::toggle_dialog_pin(const std::string& peer, bool pinned) {
    auto idp = std::make_shared<api::inputDialogPeer>();
    idp->peer = co_await resolve_peer_async(peer);
    api::messages_toggleDialogPin req;
    req.peer = std::move(idp);
    req.pinned = pinned;
    co_return co_await api().messages().toggleDialogPin(req);
}

awaitable<std::shared_ptr<api::Imessages_PeerDialogs>> TelegramClient::get_pinned_dialogs(
    int32_t folder_id) {
    api::messages_getPinnedDialogs req;
    req.folder_id = folder_id;
    co_return co_await api().messages().getPinnedDialogs(req);
}

awaitable<std::string> TelegramClient::translate_text(
    const std::string& text, const std::string& to_lang) {
    auto tw = std::make_shared<api::textWithEntities>();
    tw->text = text;
    api::messages_translateText req;
    req.text = std::vector<std::shared_ptr<api::ITextWithEntities>>{std::move(tw)};
    req.to_lang = to_lang;
    auto res = co_await api().messages().translateText(req);
    if (auto tr = std::dynamic_pointer_cast<api::messages_translateResult>(res)) {
        if (!tr->result.empty()) {
            if (auto item = std::dynamic_pointer_cast<api::textWithEntities>(tr->result[0])) {
                co_return item->text;
            }
        }
    }
    co_return std::string{};
}

awaitable<std::shared_ptr<api::Imessages_TranslatedText>> TelegramClient::translate_messages(
    const std::string& peer, const std::vector<int32_t>& msg_ids, const std::string& to_lang) {
    api::messages_translateText req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_ids;
    req.to_lang = to_lang;
    co_return co_await api().messages().translateText(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_history_ttl(
    const std::string& peer, int32_t period_seconds) {
    api::messages_setHistoryTTL req;
    req.peer = co_await resolve_peer_async(peer);
    req.period = period_seconds;
    co_return co_await api().messages().setHistoryTTL(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_forum_topic(
    const std::string& peer,
    int32_t topic_id,
    std::optional<std::string> title,
    std::optional<bool> closed) {
    api::messages_editForumTopic req;
    req.peer = co_await resolve_peer_async(peer);
    req.topic_id = topic_id;
    req.title = std::move(title);
    req.closed = closed;
    co_return co_await api().messages().editForumTopic(req);
}

awaitable<std::shared_ptr<api::Imessages_ForumTopics>> TelegramClient::get_forum_topics(
    const std::string& peer,
    const std::string& query,
    int32_t limit,
    std::optional<int64_t> icon_emoji_id,
    std::optional<bool> closed) {
    api::messages_getForumTopics req;
    req.peer = co_await resolve_peer_async(peer);
    if (!query.empty()) req.q = query;
    req.icon_emoji_id = icon_emoji_id;
    req.closed = closed;
    req.limit = limit;
    co_return co_await api().messages().getForumTopics(req);
}

awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> TelegramClient::unpin_all_messages(
    const std::string& peer, std::optional<int32_t> top_msg_id) {
    api::messages_unpinAllMessages req;
    req.peer = co_await resolve_peer_async(peer);
    req.top_msg_id = top_msg_id;
    co_return co_await api().messages().unpinAllMessages(req);
}

awaitable<std::shared_ptr<api::IReportResult>> TelegramClient::report_messages(
    const std::string& peer,
    const std::vector<int32_t>& msg_ids,
    const std::vector<uint8_t>& option,
    const std::string& message) {
    api::messages_report req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_ids;
    req.option = option;
    req.message = message;
    co_return co_await api().messages().report(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::delete_channel(
    const std::string& channel_peer) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("delete_channel: peer is not a channel/supergroup");
    api::channels_deleteChannel req;
    req.channel = std::move(ch);
    co_return co_await api().channels().deleteChannel(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_signatures(
    const std::string& channel_peer, bool enabled, bool profiles) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("toggle_signatures: peer is not a channel/supergroup");
    api::channels_toggleSignatures req;
    req.channel = std::move(ch);
    req.signatures_enabled = enabled;
    req.profiles_enabled = profiles;
    co_return co_await api().channels().toggleSignatures(req);
}

awaitable<bool> TelegramClient::set_channel_stickers(
    const std::string& channel_peer, const std::string& short_name) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("set_channel_stickers: peer is not a channel/supergroup");
    auto ss = std::make_shared<api::inputStickerSetShortName>();
    ss->short_name = short_name;
    api::channels_setStickers req;
    req.channel = std::move(ch);
    req.stickerset = std::move(ss);
    co_return co_await api().channels().setStickers(req);
}

awaitable<std::shared_ptr<api::Imessages_Chats>> TelegramClient::get_left_channels(int32_t offset) {
    api::channels_getLeftChannels req;
    req.offset = offset;
    co_return co_await api().channels().getLeftChannels(req);
}

awaitable<std::shared_ptr<api::Ichannels_SendAsPeers>> TelegramClient::get_send_as_peers(
    const std::string& peer) {
    api::channels_getSendAs req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().channels().getSendAs(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_pre_history_hidden(
    const std::string& channel_peer, bool enabled) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("toggle_pre_history_hidden: peer is not a channel/supergroup");
    api::channels_togglePreHistoryHidden req;
    req.channel = std::move(ch);
    req.enabled = enabled;
    co_return co_await api().channels().togglePreHistoryHidden(req);
}

awaitable<std::shared_ptr<api::Icontacts_Found>> TelegramClient::search_contacts(
    const std::string& query, int32_t limit) {
    api::contacts_search req;
    req.q = query;
    req.limit = limit;
    co_return co_await api().contacts().search(req);
}

awaitable<std::shared_ptr<api::Icontacts_Blocked>> TelegramClient::get_blocked_users(
    int32_t limit, int32_t offset) {
    api::contacts_getBlocked req;
    req.limit = limit;
    req.offset = offset;
    co_return co_await api().contacts().getBlocked(req);
}

// --- Chat Permissions, Photos, Protection, Join Requests & Media/Bot Helpers ---

static std::shared_ptr<api::chatBannedRights> to_tl_banned_rights(
    const ChatPermissions& perms, int32_t until_date = 0) {
    auto br = std::make_shared<api::chatBannedRights>();
    br->view_messages = false;
    br->send_messages = !perms.send_messages;
    br->send_media = !perms.send_media;
    br->send_stickers = !perms.send_stickers;
    br->send_gifs = !perms.send_gifs;
    br->send_games = !perms.send_games;
    br->send_inline = !perms.send_inline;
    br->embed_links = !perms.embed_links;
    br->send_polls = !perms.send_polls;
    br->change_info = !perms.change_info;
    br->invite_users = !perms.invite_users;
    br->pin_messages = !perms.pin_messages;
    br->manage_topics = !perms.manage_topics;
    br->send_photos = !perms.send_photos;
    br->send_videos = !perms.send_videos;
    br->send_roundvideos = !perms.send_roundvideos;
    br->send_audios = !perms.send_audios;
    br->send_voices = !perms.send_voices;
    br->send_docs = !perms.send_docs;
    br->send_plain = !perms.send_plain;
    br->until_date = until_date;
    return br;
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_chat_permissions(
    const std::string& peer, const ChatPermissions& perms) {
    api::messages_editChatDefaultBannedRights req;
    req.peer = co_await resolve_peer_async(peer);
    req.banned_rights = to_tl_banned_rights(perms);
    co_return co_await api().messages().editChatDefaultBannedRights(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_chat_permissions(
    int64_t peer_id, const ChatPermissions& perms) {
    co_return co_await set_chat_permissions(std::to_string(peer_id), perms);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_chat_messages_enabled(
    const std::string& peer, bool enabled) {
    ChatPermissions perms;
    perms.send_messages = enabled;
    perms.send_media = enabled;
    perms.send_stickers = enabled;
    perms.send_gifs = enabled;
    perms.send_games = enabled;
    perms.send_inline = enabled;
    perms.embed_links = enabled;
    perms.send_polls = enabled;
    perms.send_photos = enabled;
    perms.send_videos = enabled;
    perms.send_roundvideos = enabled;
    perms.send_audios = enabled;
    perms.send_voices = enabled;
    perms.send_docs = enabled;
    perms.send_plain = enabled;
    co_return co_await set_chat_permissions(peer, perms);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_chat_messages_enabled(
    int64_t peer_id, bool enabled) {
    co_return co_await set_chat_messages_enabled(std::to_string(peer_id), enabled);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_chat_photo(
    const std::string& peer, const std::string& file_path) {
    auto ip = co_await resolve_peer_async(peer);
    auto photo = std::make_shared<api::inputChatUploadedPhoto>();
    photo->file = co_await upload_file(file_path);

    if (auto ch = to_input_channel(ip)) {
        api::channels_editPhoto req;
        req.channel = std::move(ch);
        req.photo = std::move(photo);
        co_return co_await api().channels().editPhoto(req);
    }
    if (auto pc = std::dynamic_pointer_cast<api::inputPeerChat>(ip)) {
        api::messages_editChatPhoto req;
        req.chat_id = pc->chat_id;
        req.photo = std::move(photo);
        co_return co_await api().messages().editChatPhoto(req);
    }
    throw std::runtime_error("set_chat_photo: peer is not a chat or channel");
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::delete_chat_photo(
    const std::string& peer) {
    auto ip = co_await resolve_peer_async(peer);
    auto empty_photo = std::make_shared<api::inputChatPhotoEmpty>();

    if (auto ch = to_input_channel(ip)) {
        api::channels_editPhoto req;
        req.channel = std::move(ch);
        req.photo = std::move(empty_photo);
        co_return co_await api().channels().editPhoto(req);
    }
    if (auto pc = std::dynamic_pointer_cast<api::inputPeerChat>(ip)) {
        api::messages_editChatPhoto req;
        req.chat_id = pc->chat_id;
        req.photo = std::move(empty_photo);
        co_return co_await api().messages().editChatPhoto(req);
    }
    throw std::runtime_error("delete_chat_photo: peer is not a chat or channel");
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_no_forwards(
    const std::string& peer, bool enabled) {
    api::messages_toggleNoForwards req;
    req.peer = co_await resolve_peer_async(peer);
    req.enabled = enabled;
    co_return co_await api().messages().toggleNoForwards(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_join_to_send(
    const std::string& channel_peer, bool enabled) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("toggle_join_to_send: peer is not a channel/supergroup");
    api::channels_toggleJoinToSend req;
    req.channel = std::move(ch);
    req.enabled = enabled;
    co_return co_await api().channels().toggleJoinToSend(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_join_request(
    const std::string& channel_peer, bool enabled) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("toggle_join_request: peer is not a channel/supergroup");
    api::channels_toggleJoinRequest req;
    req.channel = std::move(ch);
    req.enabled = enabled;
    co_return co_await api().channels().toggleJoinRequest(req);
}

awaitable<std::shared_ptr<api::Imessages_ExportedChatInvites>> TelegramClient::get_chat_invites(
    const std::string& peer, bool revoked, int32_t limit) {
    api::messages_getExportedChatInvites req;
    req.peer = co_await resolve_peer_async(peer);
    req.admin_id = std::make_shared<api::inputUserSelf>();
    req.revoked = revoked;
    req.limit = limit;
    co_return co_await api().messages().getExportedChatInvites(req);
}

awaitable<std::shared_ptr<api::Imessages_ExportedChatInvite>> TelegramClient::revoke_invite_link(
    const std::string& peer, const std::string& link) {
    api::messages_editExportedChatInvite req;
    req.peer = co_await resolve_peer_async(peer);
    req.link = link;
    req.revoked = true;
    co_return co_await api().messages().editExportedChatInvite(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::approve_join_request(
    const std::string& peer, const std::string& user_peer, bool approved) {
    auto iu = to_input_user(co_await resolve_peer_async(user_peer));
    if (!iu) throw std::runtime_error("approve_join_request: user_peer is not a user");
    api::messages_hideChatJoinRequest req;
    req.peer = co_await resolve_peer_async(peer);
    req.user_id = std::move(iu);
    req.approved = approved;
    co_return co_await api().messages().hideChatJoinRequest(req);
}

awaitable<std::shared_ptr<api::Imessages_ChatInviteImporters>> TelegramClient::get_join_requests(
    const std::string& peer, int32_t limit) {
    api::messages_getChatInviteImporters req;
    req.peer = co_await resolve_peer_async(peer);
    req.requested = true;
    req.offset_user = std::make_shared<api::inputUserEmpty>();
    req.limit = limit;
    co_return co_await api().messages().getChatInviteImporters(req);
}

awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> TelegramClient::delete_user_history(
    const std::string& channel_peer, const std::string& user_peer) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("delete_user_history: peer is not a channel/supergroup");
    api::channels_deleteParticipantHistory req;
    req.channel = std::move(ch);
    req.participant = co_await resolve_peer_async(user_peer);
    co_return co_await api().channels().deleteParticipantHistory(req);
}

awaitable<void> TelegramClient::send_photo(
    const std::string& peer,
    const std::string& file_path,
    const std::string& caption,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    co_await send_file(peer, file_path, caption, std::move(keyboard), true);
}

awaitable<void> TelegramClient::send_document(
    const std::string& peer,
    const std::string& file_path,
    const std::string& caption,
    std::optional<std::vector<std::vector<InlineButton>>> keyboard) {
    co_await send_file(peer, file_path, caption, std::move(keyboard), false);
}

awaitable<void> TelegramClient::send_document_bytes(
    const std::string& peer,
    std::span<const uint8_t> bytes,
    const std::string& filename,
    const std::string& caption,
    const MessageSendOptions& opts) {
    auto input_peer = co_await resolve_peer_async(peer);
    media::FileManager fm(*this);
    auto uploaded_file = co_await fm.upload_bytes(bytes, filename);
    if (!uploaded_file) {
        throw std::runtime_error("Failed to upload in-memory document: " + filename);
    }

    std::string ext = std::filesystem::path(filename).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::string mime_type = "application/octet-stream";
    if (ext == ".csv") mime_type = "text/csv";
    else if (ext == ".txt") mime_type = "text/plain";
    else if (ext == ".json") mime_type = "application/json";
    else if (ext == ".pdf") mime_type = "application/pdf";
    else if (ext == ".zip") mime_type = "application/zip";

    auto doc_media = std::make_shared<api::inputMediaUploadedDocument>();
    doc_media->file = std::move(uploaded_file);
    doc_media->mime_type = mime_type;
    auto fn_attr = std::make_shared<api::documentAttributeFilename>();
    fn_attr->file_name = filename.empty() ? "file.bin" : std::filesystem::path(filename).filename().string();
    doc_media->attributes.push_back(std::move(fn_attr));

    api::messages_sendMedia req;
    req.peer = std::move(input_peer);
    req.media = std::move(doc_media);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.silent = opts.silent;
    req.noforwards = opts.noforwards;
    req.background = opts.background;
    req.clear_draft = opts.clear_draft;
    req.invert_media = opts.invert_media;
    req.schedule_date = opts.schedule_date;
    if (opts.parse_mode == ParseMode::Html && !opts.entities.has_value()) {
        auto parsed = parse_html(caption);
        req.message = std::move(parsed.text);
        if (!parsed.entities.empty()) {
            req.entities = std::move(parsed.entities);
        }
    } else {
        req.message = caption;
        if (opts.entities.has_value() && !opts.entities->empty()) {
            req.entities = opts.entities;
        }
    }
    if (auto markup = build_inline_markup(opts.keyboard)) {
        req.reply_markup = std::move(markup);
    }
    co_await invoke_generic(req);
}

awaitable<void> TelegramClient::send_document_bytes(
    int64_t peer_id,
    std::span<const uint8_t> bytes,
    const std::string& filename,
    const std::string& caption,
    const MessageSendOptions& opts) {
    co_await send_document_bytes(std::to_string(peer_id), bytes, filename, caption, opts);
}

namespace {

awaitable<std::shared_ptr<api::IInputMedia>> build_uploaded_media(
    TelegramClient& client,
    const MediaItem& item) {
    media::FileManager fm(client);
    std::shared_ptr<api::IInputFile> uploaded;
    if (!item.bytes.empty()) {
        uploaded = co_await fm.upload_bytes(item.bytes, item.filename);
    } else if (!item.file_path.empty()) {
        uploaded = co_await fm.upload_file(item.file_path);
    } else {
        throw std::invalid_argument("MediaItem must have either file_path or non-empty bytes");
    }
    if (!uploaded) {
        throw std::runtime_error("Failed to upload MediaItem: " + item.filename);
    }

    const MediaType kind = item.resolved_type();
    if (kind == MediaType::Photo) {
        auto pm = std::make_shared<api::inputMediaUploadedPhoto>();
        pm->file = std::move(uploaded);
        co_return pm;
    }

    auto doc = std::make_shared<api::inputMediaUploadedDocument>();
    doc->file = std::move(uploaded);
    doc->mime_type = item.resolved_mime();

    if (kind == MediaType::Video || kind == MediaType::VideoNote || kind == MediaType::Animation) {
        auto va = std::make_shared<api::documentAttributeVideo>();
        va->supports_streaming = item.supports_streaming;
        va->round_message = (kind == MediaType::VideoNote);
        va->duration = item.duration > 0.0 ? item.duration : 1.0;
        va->w = item.width;
        va->h = item.height;
        doc->attributes.push_back(std::move(va));
    } else if (kind == MediaType::Audio || kind == MediaType::Voice) {
        auto aa = std::make_shared<api::documentAttributeAudio>();
        aa->voice = (kind == MediaType::Voice);
        aa->duration = static_cast<int32_t>(item.duration);
        if (!item.title.empty()) aa->title = item.title;
        if (!item.performer.empty()) aa->performer = item.performer;
        doc->attributes.push_back(std::move(aa));
    }

    if (kind == MediaType::Animation) {
        doc->attributes.push_back(std::make_shared<api::documentAttributeAnimated>());
    }

    if (!item.filename.empty()) {
        auto fn = std::make_shared<api::documentAttributeFilename>();
        fn->file_name = std::filesystem::path(item.filename).filename().string();
        doc->attributes.push_back(std::move(fn));
    }
    co_return doc;
}

void apply_caption_and_entities(
    const std::string& caption,
    const MessageSendOptions& opts,
    std::string& out_msg,
    std::optional<std::vector<std::shared_ptr<api::IMessageEntity>>>& out_entities) {
    if (opts.parse_mode == ParseMode::Html && !opts.entities.has_value()) {
        auto parsed = parse_html(caption);
        out_msg = std::move(parsed.text);
        if (!parsed.entities.empty()) {
            out_entities = std::move(parsed.entities);
        }
    } else {
        out_msg = caption;
        if (opts.entities.has_value() && !opts.entities->empty()) {
            out_entities = opts.entities;
        }
    }
}

} // namespace

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_media(
    const std::string& peer,
    const MediaItem& item,
    const MessageSendOptions& opts) {
    auto input_peer = co_await resolve_peer_async(peer);
    auto input_media = co_await build_uploaded_media(*this, item);

    api::messages_sendMedia req;
    req.peer = std::move(input_peer);
    req.media = std::move(input_media);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.silent = opts.silent;
    req.noforwards = opts.noforwards;
    req.background = opts.background;
    req.clear_draft = opts.clear_draft;
    req.invert_media = opts.invert_media;
    req.schedule_date = opts.schedule_date;
    apply_caption_and_entities(item.caption, opts, req.message, req.entities);
    if (auto markup = build_inline_markup(opts.keyboard)) {
        req.reply_markup = std::move(markup);
    }
    if (opts.reply_to_msg_id.has_value() || opts.top_msg_id.has_value()) {
        auto rt = std::make_shared<api::inputReplyToMessage>();
        rt->reply_to_msg_id = opts.reply_to_msg_id.value_or(opts.top_msg_id.value_or(0));
        rt->top_msg_id = opts.top_msg_id;
        req.reply_to = rt;
    }
    co_return co_await api().messages().sendMedia(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_media(
    int64_t peer_id,
    const MediaItem& item,
    const MessageSendOptions& opts) {
    co_return co_await send_media(std::to_string(peer_id), item, opts);
}

awaitable<std::vector<std::shared_ptr<api::IUpdates>>> TelegramClient::send_album(
    const std::string& peer,
    const std::vector<MediaItem>& items,
    const MessageSendOptions& opts) {
    std::vector<std::shared_ptr<api::IUpdates>> results;
    if (items.empty()) co_return results;
    if (items.size() == 1) {
        results.push_back(co_await send_media(peer, items[0], opts));
        co_return results;
    }

    auto input_peer = co_await resolve_peer_async(peer);
    for (size_t start = 0; start < items.size(); start += 10) {
        api::messages_sendMultiMedia req;
        req.peer = input_peer;
        req.silent = opts.silent;
        req.noforwards = opts.noforwards;
        req.background = opts.background;
        req.clear_draft = opts.clear_draft;
        req.invert_media = opts.invert_media;
        req.schedule_date = opts.schedule_date;
        if (opts.reply_to_msg_id.has_value() || opts.top_msg_id.has_value()) {
            auto rt = std::make_shared<api::inputReplyToMessage>();
            rt->reply_to_msg_id = opts.reply_to_msg_id.value_or(opts.top_msg_id.value_or(0));
            rt->top_msg_id = opts.top_msg_id;
            req.reply_to = rt;
        }

        const size_t end = std::min(items.size(), start + 10);
        for (size_t idx = start; idx < end; ++idx) {
            auto sm = std::make_shared<api::inputSingleMedia>();
            sm->media = co_await build_uploaded_media(*this, items[idx]);
            sm->random_id = static_cast<int64_t>(crypto::random_uint64());
            if (!items[idx].caption.empty()) {
                apply_caption_and_entities(items[idx].caption, opts, sm->message, sm->entities);
            }
            req.multi_media.push_back(std::move(sm));
        }
        results.push_back(co_await api().messages().sendMultiMedia(req));
    }
    co_return results;
}

awaitable<std::vector<std::shared_ptr<api::IUpdates>>> TelegramClient::send_album(
    int64_t peer_id,
    const std::vector<MediaItem>& items,
    const MessageSendOptions& opts) {
    co_return co_await send_album(std::to_string(peer_id), items, opts);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_location(
    const std::string& peer, double lat, double lon) {
    auto gp = std::make_shared<api::inputGeoPoint>();
    gp->lat = lat;
    gp->long_ = lon;
    auto media = std::make_shared<api::inputMediaGeoPoint>();
    media->geo_point = std::move(gp);

    api::messages_sendMedia req;
    req.peer = co_await resolve_peer_async(peer);
    req.media = std::move(media);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_return co_await api().messages().sendMedia(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_contact(
    const std::string& peer,
    const std::string& phone,
    const std::string& first_name,
    const std::string& last_name) {
    auto media = std::make_shared<api::inputMediaContact>();
    media->phone_number = phone;
    media->first_name = first_name;
    media->last_name = last_name;

    api::messages_sendMedia req;
    req.peer = co_await resolve_peer_async(peer);
    req.media = std::move(media);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_return co_await api().messages().sendMedia(req);
}

awaitable<std::shared_ptr<api::Imessages_MessageReactionsList>> TelegramClient::get_message_reactions(
    const std::string& peer, int32_t msg_id, int32_t limit) {
    api::messages_getMessageReactionsList req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.limit = limit;
    co_return co_await api().messages().getMessageReactionsList(req);
}

awaitable<std::vector<std::shared_ptr<api::message>>> TelegramClient::get_unread_mentions(
    const std::string& peer, int32_t limit) {
    api::messages_getUnreadMentions req;
    req.peer = co_await resolve_peer_async(peer);
    req.limit = limit;
    auto obj = co_await api().messages().getUnreadMentions(req);
    co_return extract_messages_from_object(obj);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::delete_scheduled_messages(
    const std::string& peer, const std::vector<int32_t>& msg_ids) {
    api::messages_deleteScheduledMessages req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_ids;
    co_return co_await api().messages().deleteScheduledMessages(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_scheduled_now(
    const std::string& peer, const std::vector<int32_t>& msg_ids) {
    api::messages_sendScheduledMessages req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_ids;
    co_return co_await api().messages().sendScheduledMessages(req);
}

awaitable<std::shared_ptr<api::Iaccount_Password>> TelegramClient::get_password_info() {
    api::account_getPassword req;
    co_return co_await api().account().getPassword(req);
}

awaitable<std::shared_ptr<api::IGlobalPrivacySettings>> TelegramClient::set_global_privacy(
    bool archive_and_mute_new_noncontact_peers) {
    auto settings = std::make_shared<api::globalPrivacySettings>();
    settings->archive_and_mute_new_noncontact_peers = archive_and_mute_new_noncontact_peers;
    api::account_setGlobalPrivacySettings req;
    req.settings = std::move(settings);
    co_return co_await api().account().setGlobalPrivacySettings(req);
}

awaitable<std::vector<std::shared_ptr<api::IBotCommand>>> TelegramClient::get_bot_commands(
    std::shared_ptr<api::IBotCommandScope> scope, const std::string& lang_code) {
    api::bots_getBotCommands req;
    req.scope = scope ? std::move(scope) : std::make_shared<api::botCommandScopeDefault>();
    req.lang_code = lang_code;
    co_return co_await api().bots().getBotCommands(req);
}

awaitable<bool> TelegramClient::delete_bot_commands(
    std::shared_ptr<api::IBotCommandScope> scope, const std::string& lang_code) {
    api::bots_resetBotCommands req;
    req.scope = scope ? std::move(scope) : std::make_shared<api::botCommandScopeDefault>();
    req.lang_code = lang_code;
    co_return co_await api().bots().resetBotCommands(req);
}

// --- Forums, Channels, Boosts, Stars, Rich Media, Folders, Stickers & Config ---

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_forum(
    const std::string& channel_peer, bool enabled, bool tabs, bool sidebar) {
    auto ch = co_await resolve_input_channel_async(channel_peer, "toggle_forum");
    api::channels_toggleForum req;
    req.channel = std::move(ch);
    req.enabled = enabled;
    req.tabs = tabs;
    req.sidebar = sidebar;
    co_return co_await api().channels().toggleForum(req);
}

awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> TelegramClient::delete_forum_topic(
    const std::string& peer, int32_t topic_id) {
    api::messages_deleteTopicHistory req;
    req.peer = co_await resolve_peer_async(peer);
    req.top_msg_id = topic_id;
    co_return co_await api().messages().deleteTopicHistory(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::pin_forum_topic(
    const std::string& peer, int32_t topic_id, bool pinned) {
    api::messages_updatePinnedForumTopic req;
    req.peer = co_await resolve_peer_async(peer);
    req.topic_id = topic_id;
    req.pinned = pinned;
    co_return co_await api().messages().updatePinnedForumTopic(req);
}

awaitable<bool> TelegramClient::set_discussion_group(
    const std::string& broadcast_peer, const std::string& group_peer) {
    auto bch = to_input_channel(co_await resolve_peer_async(broadcast_peer));
    if (!bch) throw std::runtime_error("set_discussion_group: broadcast_peer is not a channel");
    std::shared_ptr<api::IInputChannel> gch;
    if (group_peer.empty()) {
        gch = std::make_shared<api::inputChannelEmpty>();
    } else {
        gch = to_input_channel(co_await resolve_peer_async(group_peer));
        if (!gch) throw std::runtime_error("set_discussion_group: group_peer is not a channel/supergroup");
    }
    api::channels_setDiscussionGroup req;
    req.broadcast = std::move(bch);
    req.group = std::move(gch);
    co_return co_await api().channels().setDiscussionGroup(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_anti_spam(
    const std::string& channel_peer, bool enabled) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("toggle_anti_spam: peer is not a channel/supergroup");
    api::channels_toggleAntiSpam req;
    req.channel = std::move(ch);
    req.enabled = enabled;
    co_return co_await api().channels().toggleAntiSpam(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_channel_reactions_all(
    const std::string& peer, bool allow_custom) {
    auto rx = std::make_shared<api::chatReactionsAll>();
    rx->allow_custom = allow_custom;
    api::messages_setChatAvailableReactions req;
    req.peer = co_await resolve_peer_async(peer);
    req.available_reactions = std::move(rx);
    co_return co_await api().messages().setChatAvailableReactions(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::disable_channel_reactions(
    const std::string& peer) {
    api::messages_setChatAvailableReactions req;
    req.peer = co_await resolve_peer_async(peer);
    req.available_reactions = std::make_shared<api::chatReactionsNone>();
    co_return co_await api().messages().setChatAvailableReactions(req);
}

awaitable<std::shared_ptr<api::Imessages_InactiveChats>> TelegramClient::get_inactive_channels() {
    api::channels_getInactiveChannels req;
    co_return co_await api().channels().getInactiveChannels(req);
}

awaitable<std::shared_ptr<api::Ipremium_BoostsStatus>> TelegramClient::get_boosts_status(
    const std::string& peer) {
    api::premium_getBoostsStatus req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().premium().getBoostsStatus(req);
}

awaitable<std::shared_ptr<api::Ipremium_MyBoosts>> TelegramClient::apply_boost(
    const std::string& peer, const std::vector<int32_t>& slots) {
    api::premium_applyBoost req;
    req.peer = co_await resolve_peer_async(peer);
    if (!slots.empty()) req.slots = slots;
    co_return co_await api().premium().applyBoost(req);
}

awaitable<std::shared_ptr<api::Ipremium_MyBoosts>> TelegramClient::get_my_boosts() {
    api::premium_getMyBoosts req;
    co_return co_await api().premium().getMyBoosts(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarsStatus>> TelegramClient::get_stars_status(
    const std::string& peer) {
    api::payments_getStarsStatus req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().payments().getStarsStatus(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGifts>> TelegramClient::get_star_gifts() {
    api::payments_getStarGifts req;
    req.hash = 0;
    co_return co_await api().payments().getStarGifts(req);
}

awaitable<void> TelegramClient::send_video(
    const std::string& peer,
    const std::string& file_path,
    double duration,
    int32_t width,
    int32_t height,
    const std::string& caption) {
    auto ip = co_await resolve_peer_async(peer);
    auto uploaded = co_await upload_file(file_path);

    auto v_attr = std::make_shared<api::documentAttributeVideo>();
    v_attr->supports_streaming = true;
    v_attr->duration = duration;
    v_attr->w = width;
    v_attr->h = height;

    auto fn_attr = std::make_shared<api::documentAttributeFilename>();
    fn_attr->file_name = std::filesystem::path(file_path).filename().string();

    auto dm = std::make_shared<api::inputMediaUploadedDocument>();
    dm->file = std::move(uploaded);
    dm->mime_type = "video/mp4";
    dm->attributes = {std::move(v_attr), std::move(fn_attr)};

    api::messages_sendMedia req;
    req.peer = std::move(ip);
    req.media = std::move(dm);
    req.message = caption;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_await invoke_generic(req);
}

awaitable<void> TelegramClient::send_video_note(
    const std::string& peer,
    const std::string& file_path,
    double duration,
    int32_t length) {
    auto ip = co_await resolve_peer_async(peer);
    auto uploaded = co_await upload_file(file_path);

    auto v_attr = std::make_shared<api::documentAttributeVideo>();
    v_attr->round_message = true;
    v_attr->supports_streaming = true;
    v_attr->duration = duration;
    v_attr->w = length;
    v_attr->h = length;

    auto dm = std::make_shared<api::inputMediaUploadedDocument>();
    dm->file = std::move(uploaded);
    dm->mime_type = "video/mp4";
    dm->attributes = {std::move(v_attr)};

    api::messages_sendMedia req;
    req.peer = std::move(ip);
    req.media = std::move(dm);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_await invoke_generic(req);
}

awaitable<void> TelegramClient::send_audio(
    const std::string& peer,
    const std::string& file_path,
    int32_t duration,
    const std::string& title,
    const std::string& performer,
    const std::string& caption) {
    auto ip = co_await resolve_peer_async(peer);
    auto uploaded = co_await upload_file(file_path);

    auto a_attr = std::make_shared<api::documentAttributeAudio>();
    a_attr->voice = false;
    a_attr->duration = duration;
    if (!title.empty()) a_attr->title = title;
    if (!performer.empty()) a_attr->performer = performer;

    auto fn_attr = std::make_shared<api::documentAttributeFilename>();
    fn_attr->file_name = std::filesystem::path(file_path).filename().string();

    auto dm = std::make_shared<api::inputMediaUploadedDocument>();
    dm->file = std::move(uploaded);
    dm->mime_type = "audio/mpeg";
    dm->attributes = {std::move(a_attr), std::move(fn_attr)};

    api::messages_sendMedia req;
    req.peer = std::move(ip);
    req.media = std::move(dm);
    req.message = caption;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_await invoke_generic(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_dice(
    const std::string& peer, const std::string& emoticon) {
    auto media = std::make_shared<api::inputMediaDice>();
    media->emoticon = emoticon;
    api::messages_sendMedia req;
    req.peer = co_await resolve_peer_async(peer);
    req.media = std::move(media);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_return co_await api().messages().sendMedia(req);
}

awaitable<std::vector<std::shared_ptr<api::IReadParticipantDate>>> TelegramClient::get_message_read_participants(
    const std::string& peer, int32_t msg_id) {
    api::messages_getMessageReadParticipants req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    co_return co_await api().messages().getMessageReadParticipants(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::save_message(
    const std::string& from_peer, const std::vector<int32_t>& msg_ids) {
    co_return co_await forward_messages("me", from_peer, msg_ids, false);
}

awaitable<bool> TelegramClient::hide_peer_settings_bar(const std::string& peer) {
    api::messages_hidePeerSettingsBar req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().messages().hidePeerSettingsBar(req);
}

awaitable<bool> TelegramClient::update_birthday(
    std::optional<int32_t> day, std::optional<int32_t> month, std::optional<int32_t> year) {
    api::account_updateBirthday req;
    if (day.has_value() && month.has_value()) {
        auto bd = std::make_shared<api::birthday>();
        bd->day = *day;
        bd->month = *month;
        bd->year = year;
        req.birthday = std::move(bd);
    }
    co_return co_await api().account().updateBirthday(req);
}

awaitable<std::shared_ptr<api::Imessages_SavedGifs>> TelegramClient::get_saved_gifs() {
    api::messages_getSavedGifs req;
    req.hash = 0;
    co_return co_await api().messages().getSavedGifs(req);
}

awaitable<std::shared_ptr<api::Imessages_AllStickers>> TelegramClient::get_all_stickers() {
    api::messages_getAllStickers req;
    req.hash = 0;
    co_return co_await api().messages().getAllStickers(req);
}

awaitable<std::shared_ptr<api::Imessages_RecentStickers>> TelegramClient::get_recent_stickers(
    bool attached) {
    api::messages_getRecentStickers req;
    req.attached = attached;
    req.hash = 0;
    co_return co_await api().messages().getRecentStickers(req);
}

awaitable<bool> TelegramClient::fave_sticker(
    const std::shared_ptr<api::IDocument>& doc, bool unfave) {
    auto d = std::dynamic_pointer_cast<api::document>(doc);
    if (!d) throw std::invalid_argument("fave_sticker: invalid or null IDocument");
    auto in_doc = std::make_shared<api::inputDocument>();
    in_doc->id = d->id;
    in_doc->access_hash = d->access_hash;
    in_doc->file_reference = d->file_reference;
    api::messages_faveSticker req;
    req.id = std::move(in_doc);
    req.unfave = unfave;
    co_return co_await api().messages().faveSticker(req);
}

awaitable<std::shared_ptr<api::Imessages_DialogFilters>> TelegramClient::get_dialog_filters() {
    api::messages_getDialogFilters req;
    co_return co_await api().messages().getDialogFilters(req);
}

awaitable<bool> TelegramClient::update_dialog_filter(
    int32_t id, const std::string& title, const std::vector<std::string>& include_peers) {
    auto tw = std::make_shared<api::textWithEntities>();
    tw->text = title;
    auto df = std::make_shared<api::dialogFilter>();
    df->id = id;
    df->title = std::move(tw);
    for (const auto& p : include_peers) {
        df->include_peers.push_back(co_await resolve_peer_async(p));
    }
    api::messages_updateDialogFilter req;
    req.id = id;
    req.filter = std::move(df);
    co_return co_await api().messages().updateDialogFilter(req);
}

awaitable<bool> TelegramClient::delete_dialog_filter(int32_t id) {
    api::messages_updateDialogFilter req;
    req.id = id;
    co_return co_await api().messages().updateDialogFilter(req);
}

awaitable<std::shared_ptr<api::IConfig>> TelegramClient::get_config() {
    api::help_getConfig req;
    co_return co_await api().help().getConfig(req);
}

// --- Granular Messaging, Moderation, Stories, Saved Dialogs & Bots ---

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::restrict_user(
    const std::string& channel_peer,
    const std::string& user_peer,
    const ChatPermissions& perms,
    int32_t until_date) {
    auto ch_peer = co_await resolve_peer_async(channel_peer);
    auto ch = to_input_channel(ch_peer);
    if (!ch) throw std::runtime_error("restrict_user: peer is not a channel/supergroup");

    api::channels_editBanned req;
    req.channel = std::move(ch);
    req.participant = co_await resolve_peer_async(user_peer);
    req.banned_rights = to_tl_banned_rights(perms, until_date);
    co_return co_await api().channels().editBanned(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::restrict_user(
    int64_t channel_id,
    int64_t user_id,
    const ChatPermissions& perms,
    int32_t until_date) {
    co_return co_await restrict_user(std::to_string(channel_id), std::to_string(user_id), perms, until_date);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_message_ex(
    std::shared_ptr<api::IInputPeer> peer,
    const std::string& text,
    const MessageSendOptions& opts) {
    api::messages_sendMessage req;
    req.peer = std::move(peer);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.silent = opts.silent;
    req.noforwards = opts.noforwards;
    req.background = opts.background;
    req.clear_draft = opts.clear_draft;
    req.no_webpage = opts.no_webpage;
    req.invert_media = opts.invert_media;
    req.schedule_date = opts.schedule_date;
    populate_text_and_entities(text, opts, req.message, req.entities);
    if (auto markup = build_inline_markup(opts.keyboard)) {
        req.reply_markup = std::move(markup);
    }
    if (opts.reply_to_msg_id.has_value() || opts.top_msg_id.has_value()) {
        auto rt = std::make_shared<api::inputReplyToMessage>();
        rt->reply_to_msg_id = opts.reply_to_msg_id.value_or(opts.top_msg_id.value_or(0));
        rt->top_msg_id = opts.top_msg_id;
        req.reply_to = rt;
    }
    bool retry_without_emoji = false;
    try {
        co_return co_await api().messages().sendMessage(req);
    } catch (const RpcException& e) {
        if (!opts.fallback_plain_on_emoji_error || !is_custom_emoji_rpc_error(e) ||
            !req.entities.has_value()) {
            throw;
        }
        retry_without_emoji = true;
    }
    if (retry_without_emoji) {
        auto stripped = strip_custom_emoji_entities(*req.entities);
        if (stripped.empty()) {
            req.entities.reset();
        } else {
            req.entities = std::move(stripped);
        }
        req.random_id = static_cast<int64_t>(crypto::random_uint64());
    }
    co_return co_await api().messages().sendMessage(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_message_ex(
    const std::string& peer,
    const std::string& text,
    const MessageSendOptions& opts) {
    auto input_peer = co_await resolve_peer_async(peer);
    co_return co_await send_message_ex(std::move(input_peer), text, opts);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_message_ex(
    int64_t chat_id,
    const std::string& text,
    const MessageSendOptions& opts) {
    co_return co_await send_message_ex(std::to_string(chat_id), text, opts);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::forward_messages_ex(
    const std::string& to_peer,
    const std::string& from_peer,
    const std::vector<int32_t>& msg_ids,
    bool drop_author,
    bool drop_media_captions,
    bool silent,
    bool noforwards,
    std::optional<int32_t> top_msg_id,
    std::optional<int32_t> schedule_date) {
    api::messages_forwardMessages req;
    req.from_peer = co_await resolve_peer_async(from_peer);
    req.to_peer = co_await resolve_peer_async(to_peer);
    req.id = msg_ids;
    req.random_id.reserve(msg_ids.size());
    for (size_t i = 0; i < msg_ids.size(); ++i) {
        req.random_id.push_back(static_cast<int64_t>(crypto::random_uint64()));
    }
    req.drop_author = drop_author;
    req.drop_media_captions = drop_media_captions;
    req.silent = silent;
    req.noforwards = noforwards;
    req.top_msg_id = top_msg_id;
    req.schedule_date = schedule_date;
    co_return co_await api().messages().forwardMessages(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::copy_message(
    const std::string& to_peer,
    const std::string& from_peer,
    int32_t msg_id,
    bool silent,
    bool noforwards,
    std::optional<int32_t> top_msg_id) {
    co_return co_await forward_messages_ex(
        to_peer, from_peer, {msg_id}, true, false, silent, noforwards, top_msg_id, std::nullopt);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_comment(
    const std::string& channel_peer,
    int32_t post_msg_id,
    const std::string& text,
    std::optional<std::vector<std::shared_ptr<api::IMessageEntity>>> entities) {
    auto disc_res = co_await get_discussion_message(channel_peer, post_msg_id);
    auto dm = std::dynamic_pointer_cast<api::messages_discussionMessage>(disc_res);
    if (!dm || dm->messages.empty()) {
        throw std::runtime_error("send_comment: no discussion thread found for post");
    }

    int32_t root_msg_id = 0;
    int64_t disc_channel_id = 0;
    if (auto msg = std::dynamic_pointer_cast<api::message>(dm->messages.front())) {
        root_msg_id = msg->id;
        if (auto pc = std::dynamic_pointer_cast<api::peerChannel>(msg->peer_id)) {
            disc_channel_id = pc->channel_id;
        }
    }
    if (root_msg_id == 0) {
        throw std::runtime_error("send_comment: invalid discussion root message");
    }

    std::shared_ptr<api::IInputPeer> target_peer;
    for (const auto& c : dm->chats) {
        if (auto ch = std::dynamic_pointer_cast<api::channel>(c)) {
            if (disc_channel_id == 0 || ch->id == disc_channel_id) {
                auto ipc = std::make_shared<api::inputPeerChannel>();
                ipc->channel_id = ch->id;
                ipc->access_hash = ch->access_hash.value_or(0);
                target_peer = std::move(ipc);
                break;
            }
        }
    }
    if (!target_peer) {
        if (disc_channel_id == 0) {
            throw std::runtime_error("send_comment: discussion group peer not found");
        }
        target_peer = resolve_peer(disc_channel_id);
    }

    co_return co_await send_message_ex(
        std::move(target_peer), text, std::nullopt, std::move(entities), root_msg_id);
}

awaitable<std::shared_ptr<api::Imessages_MessageViews>> TelegramClient::get_message_views(
    const std::string& peer,
    const std::vector<int32_t>& msg_ids,
    bool increment) {
    api::messages_getMessagesViews req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_ids;
    req.increment = increment;
    co_return co_await api().messages().getMessagesViews(req);
}

static awaitable<std::vector<std::shared_ptr<api::IUser>>> fetch_channel_participants_filtered(
    TelegramClient& client,
    const std::string& channel_peer,
    std::shared_ptr<api::IChannelParticipantsFilter> filter,
    int32_t limit) {
    auto ch_peer = co_await client.resolve_peer_async(channel_peer);
    auto ch = std::dynamic_pointer_cast<api::inputPeerChannel>(ch_peer);
    if (!ch) throw std::runtime_error("participant query: peer is not a channel/supergroup");

    auto ic = std::make_shared<api::inputChannel>();
    ic->channel_id = ch->channel_id;
    ic->access_hash = ch->access_hash;

    api::channels_getParticipants req;
    req.channel = std::move(ic);
    req.filter = std::move(filter);
    req.offset = 0;
    req.limit = limit;
    req.hash = 0;
    auto res = co_await client.api().channels().getParticipants(req);
    if (auto cp = std::dynamic_pointer_cast<api::channels_channelParticipants>(res)) {
        co_return cp->users;
    }
    co_return std::vector<std::shared_ptr<api::IUser>>{};
}

awaitable<std::vector<std::shared_ptr<api::IUser>>> TelegramClient::get_banned_users(
    const std::string& channel_peer,
    const std::string& query,
    int32_t limit) {
    auto f = std::make_shared<api::channelParticipantsBanned>();
    f->q = query;
    co_return co_await fetch_channel_participants_filtered(*this, channel_peer, std::move(f), limit);
}

awaitable<std::vector<std::shared_ptr<api::IUser>>> TelegramClient::search_participants(
    const std::string& channel_peer,
    const std::string& query,
    int32_t limit) {
    auto f = std::make_shared<api::channelParticipantsSearch>();
    f->q = query;
    co_return co_await fetch_channel_participants_filtered(*this, channel_peer, std::move(f), limit);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::convert_group_to_supergroup(int64_t chat_id) {
    api::messages_migrateChat req;
    req.chat_id = chat_id;
    co_return co_await api().messages().migrateChat(req);
}

awaitable<std::shared_ptr<api::Imessages_Chats>> TelegramClient::get_common_chats(
    const std::string& user_peer,
    int32_t limit,
    int64_t max_id) {
    auto u_peer = co_await resolve_peer_async(user_peer);
    auto iu = to_input_user(u_peer);
    if (!iu) throw std::runtime_error("get_common_chats: peer is not a user");

    api::messages_getCommonChats req;
    req.user_id = std::move(iu);
    req.max_id = max_id;
    req.limit = limit;
    co_return co_await api().messages().getCommonChats(req);
}

awaitable<std::vector<std::shared_ptr<api::IContactStatus>>> TelegramClient::get_statuses() {
    api::contacts_getStatuses req;
    co_return co_await api().contacts().getStatuses(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_story(
    const std::string& peer,
    const std::string& file_path,
    const std::string& caption,
    bool pinned,
    bool noforwards,
    std::optional<int32_t> period) {
    auto uploaded = co_await upload_file(file_path);
    auto media = std::make_shared<api::inputMediaUploadedPhoto>();
    media->file = std::move(uploaded);

    api::stories_sendStory req;
    req.peer = co_await resolve_peer_async(peer);
    req.media = std::move(media);
    if (!caption.empty()) req.caption = caption;
    req.pinned = pinned;
    req.noforwards = noforwards;
    req.period = period;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.privacy_rules.push_back(std::make_shared<api::inputPrivacyValueAllowAll>());
    co_return co_await api().stories().sendStory(req);
}

awaitable<std::vector<int32_t>> TelegramClient::delete_stories(
    const std::string& peer,
    const std::vector<int32_t>& story_ids) {
    api::stories_deleteStories req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_ids;
    co_return co_await api().stories().deleteStories(req);
}

awaitable<std::vector<int32_t>> TelegramClient::read_stories(
    const std::string& peer,
    int32_t max_id) {
    api::stories_readStories req;
    req.peer = co_await resolve_peer_async(peer);
    req.max_id = max_id;
    co_return co_await api().stories().readStories(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_story_reaction(
    const std::string& peer,
    int32_t story_id,
    const std::string& emoticon,
    bool add_to_recent) {
    auto reaction = std::make_shared<api::reactionEmoji>();
    reaction->emoticon = emoticon;

    api::stories_sendReaction req;
    req.peer = co_await resolve_peer_async(peer);
    req.story_id = story_id;
    req.reaction = std::move(reaction);
    req.add_to_recent = add_to_recent;
    co_return co_await api().stories().sendReaction(req);
}

awaitable<std::vector<std::shared_ptr<api::IDocument>>> TelegramClient::get_custom_emoji_documents(
    const std::vector<int64_t>& document_ids) {
    api::messages_getCustomEmojiDocuments req;
    req.document_id = document_ids;
    co_return co_await api().messages().getCustomEmojiDocuments(req);
}

awaitable<std::shared_ptr<api::Imessages_SavedDialogs>> TelegramClient::get_saved_dialogs(
    int32_t limit,
    int32_t offset_date,
    bool exclude_pinned) {
    api::messages_getSavedDialogs req;
    req.exclude_pinned = exclude_pinned;
    req.offset_date = offset_date;
    req.offset_id = 0;
    req.offset_peer = std::make_shared<api::inputPeerEmpty>();
    req.limit = limit;
    req.hash = 0;
    co_return co_await api().messages().getSavedDialogs(req);
}

awaitable<std::shared_ptr<api::Imessages_Messages>> TelegramClient::get_saved_history(
    const std::string& peer,
    int32_t limit,
    int32_t offset_id) {
    api::messages_getSavedHistory req;
    req.peer = co_await resolve_peer_async(peer);
    req.offset_id = offset_id;
    req.offset_date = 0;
    req.add_offset = 0;
    req.limit = limit;
    req.max_id = 0;
    req.min_id = 0;
    req.hash = 0;
    co_return co_await api().messages().getSavedHistory(req);
}

awaitable<bool> TelegramClient::reorder_dialog_filters(const std::vector<int32_t>& order) {
    api::messages_updateDialogFiltersOrder req;
    req.order = order;
    co_return co_await api().messages().updateDialogFiltersOrder(req);
}

awaitable<bool> TelegramClient::set_bot_menu_button(
    const std::string& bot_peer,
    const std::string& text,
    const std::string& url) {
    auto u_peer = co_await resolve_peer_async(bot_peer);
    auto iu = to_input_user(u_peer);
    if (!iu) throw std::runtime_error("set_bot_menu_button: peer is not a user/bot");

    api::bots_setBotMenuButton req;
    req.user_id = std::move(iu);
    if (text.empty() || url.empty()) {
        req.button = std::make_shared<api::botMenuButtonDefault>();
    } else {
        auto btn = std::make_shared<api::botMenuButton>();
        btn->text = text;
        btn->url = url;
        req.button = std::move(btn);
    }
    co_return co_await api().bots().setBotMenuButton(req);
}

awaitable<std::shared_ptr<api::Ibots_BotInfo>> TelegramClient::get_bot_info(
    const std::string& bot_peer,
    const std::string& lang_code) {
    api::bots_getBotInfo req;
    if (!bot_peer.empty()) {
        auto u_peer = co_await resolve_peer_async(bot_peer);
        auto iu = to_input_user(u_peer);
        if (!iu) throw std::runtime_error("get_bot_info: peer is not a user/bot");
        req.bot = std::move(iu);
    }
    req.lang_code = lang_code;
    co_return co_await api().bots().getBotInfo(req);
}

awaitable<bool> TelegramClient::set_bot_info(
    const std::string& bot_peer,
    const std::string& lang_code,
    const std::string& name,
    const std::string& about,
    const std::string& description) {
    api::bots_setBotInfo req;
    if (!bot_peer.empty()) {
        auto u_peer = co_await resolve_peer_async(bot_peer);
        auto iu = to_input_user(u_peer);
        if (!iu) throw std::runtime_error("set_bot_info: peer is not a user/bot");
        req.bot = std::move(iu);
    }
    req.lang_code = lang_code;
    if (!name.empty()) req.name = name;
    if (!about.empty()) req.about = about;
    if (!description.empty()) req.description = description;
    co_return co_await api().bots().setBotInfo(req);
}

awaitable<std::shared_ptr<api::IInputUser>> TelegramClient::resolve_input_user_async(
    const std::string& peer, const char* caller) {
    auto resolved = co_await resolve_peer_async(peer);
    auto iu = to_input_user(resolved);
    if (!iu) {
        throw std::runtime_error(std::string(caller) + ": peer is not a user/bot");
    }
    co_return iu;
}

awaitable<std::shared_ptr<api::IInputChannel>> TelegramClient::resolve_input_channel_async(
    const std::string& peer, const char* caller) {
    auto resolved = co_await resolve_peer_async(peer);
    auto ch = to_input_channel(resolved);
    if (!ch) {
        throw std::runtime_error(std::string(caller) + ": peer is not a channel/supergroup");
    }
    co_return ch;
}

// --- Layer 230-237: Channels news, share themes, AI compose, transcription & no-paid tokens ---

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_channel_news(
    const std::string& channel_peer, bool news) {
    api::channels_editChannelNews req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "edit_channel_news");
    req.news = news;
    co_return co_await api().channels().editChannelNews(req);
}

awaitable<std::shared_ptr<api::IExportedNoPaidMessagesToken>> TelegramClient::export_no_paid_messages_token(
    bool revoke, bool temporary) {
    api::contacts_exportNoPaidMessagesToken req;
    req.revoke = revoke;
    req.temporary = temporary;
    co_return co_await api().contacts().exportNoPaidMessagesToken(req);
}

awaitable<std::shared_ptr<api::IUser>> TelegramClient::import_no_paid_messages_token(
    const std::string& user_peer, const std::string& token) {
    api::contacts_importNoPaidMessagesToken req;
    req.user_id = co_await resolve_input_user_async(user_peer, "import_no_paid_messages_token");
    req.token = token;
    co_return co_await api().contacts().importNoPaidMessagesToken(req);
}

awaitable<bool> TelegramClient::set_share_theme(
    const std::string& peer, std::shared_ptr<api::IShareTheme> theme) {
    api::messages_setShareTheme req;
    req.peer = co_await resolve_peer_async(peer);
    req.theme = theme ? std::move(theme) : std::make_shared<api::shareThemeDefault>();
    co_return co_await api().messages().setShareTheme(req);
}

awaitable<std::shared_ptr<api::IShareThemeBackdrops>> TelegramClient::get_share_theme_backdrops(
    int32_t hash) {
    api::messages_getShareThemeBackdrops req;
    req.hash = hash;
    co_return co_await api().messages().getShareThemeBackdrops(req);
}

awaitable<bool> TelegramClient::set_ai_compose_chat_style(
    const std::string& peer, std::shared_ptr<api::IInputAiComposeStyle> style) {
    api::aicompose_setChatStyle req;
    req.peer = co_await resolve_peer_async(peer);
    if (style) req.style = std::move(style);
    co_return co_await api().aicompose().setChatStyle(req);
}

awaitable<std::shared_ptr<api::Imessages_TranscribedAudio>> TelegramClient::transcribe_audio_file(
    const std::string& file_path) {
    api::messages_transcribeAudioFile req;
    req.file = co_await upload_file(file_path);
    co_return co_await api().messages().transcribeAudioFile(req);
}

awaitable<std::vector<std::string>> TelegramClient::get_transcription_langs(const std::string& peer) {
    api::messages_getTranscriptionLangs req;
    if (!peer.empty()) req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().messages().getTranscriptionLangs(req);
}

awaitable<std::vector<std::shared_ptr<api::ITranscriptionModel>>> TelegramClient::get_transcription_models(
    int32_t version) {
    api::messages_getTranscriptionModels req;
    req.version = version;
    co_return co_await api().messages().getTranscriptionModels(req);
}

awaitable<std::vector<std::shared_ptr<api::IVoipModel>>> TelegramClient::get_voip_models(
    int32_t version) {
    api::messages_getVoipModels req;
    req.version = version;
    co_return co_await api().messages().getVoipModels(req);
}

awaitable<bool> TelegramClient::report_not_spam(const std::string& peer) {
    api::messages_reportNotSpam req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().messages().reportNotSpam(req);
}

awaitable<bool> TelegramClient::cancel_web_token_authorization(const std::string& web_auth_token) {
    api::auth_cancelWebTokenAuthorization req;
    req.web_auth_token = web_auth_token;
    co_return co_await api().auth().cancelWebTokenAuthorization(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_sim_bind_state() {
    api::account_getSimBindState req;
    co_return co_await api().account().getSimBindState(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::report_sim_state(
    bool sim_present, bool sim_changed, std::shared_ptr<api::IInputSimInfo> sim) {
    api::account_reportSimState req;
    req.sim_present = sim_present;
    req.sim_changed = sim_changed;
    if (sim) req.sim = std::move(sim);
    co_return co_await api().account().reportSimState(req);
}

// --- Layer 230-237: Bot & message widgets, bot usernames, settings & verification ---

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_widget(
    const std::string& peer,
    int32_t width,
    int32_t height,
    const std::string& html,
    const std::string& text,
    bool allow_queries,
    bool shared_widget,
    const std::string& public_data,
    const std::string& chat_data,
    const MessageSendOptions& opts) {
    auto widget = std::make_shared<api::inputMediaWidget>();
    widget->allow_queries = allow_queries;
    widget->shared_widget = shared_widget;
    widget->width = width;
    widget->height = height;
    widget->html = html;
    if (!public_data.empty()) widget->public_data = public_data;
    if (!chat_data.empty()) widget->chat_data = chat_data;

    api::messages_sendMedia req;
    req.peer = co_await resolve_peer_async(peer);
    req.media = std::move(widget);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.silent = opts.silent;
    req.noforwards = opts.noforwards;
    req.background = opts.background;
    req.clear_draft = opts.clear_draft;
    req.invert_media = opts.invert_media;
    req.schedule_date = opts.schedule_date;
    populate_text_and_entities(text, opts, req.message, req.entities);
    if (auto markup = build_inline_markup(opts.keyboard)) {
        req.reply_markup = std::move(markup);
    }
    if (opts.reply_to_msg_id.has_value() || opts.top_msg_id.has_value()) {
        auto rt = std::make_shared<api::inputReplyToMessage>();
        rt->reply_to_msg_id = opts.reply_to_msg_id.value_or(opts.top_msg_id.value_or(0));
        rt->top_msg_id = opts.top_msg_id;
        req.reply_to = rt;
    }
    co_return co_await api().messages().sendMedia(req);
}

awaitable<std::shared_ptr<api::Imessages_BotWidgetQueryAnswer>> TelegramClient::get_bot_widget_query_answer(
    const std::string& peer,
    int32_t msg_id,
    std::shared_ptr<api::IWidgetQueryType> query_type,
    const std::vector<uint8_t>& data) {
    api::messages_getBotWidgetQueryAnswer req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.query_type = query_type ? std::move(query_type) : std::make_shared<api::widgetQueryTypeData>();
    req.data = data;
    co_return co_await api().messages().getBotWidgetQueryAnswer(req);
}

awaitable<bool> TelegramClient::set_bot_widget_query_answer(
    int64_t query_id, const std::optional<std::string>& result) {
    api::messages_setBotWidgetQueryAnswer req;
    req.query_id = query_id;
    req.result = result;
    co_return co_await api().messages().setBotWidgetQueryAnswer(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_message_widget_data(
    const std::string& peer,
    int32_t msg_id,
    const std::optional<std::string>& public_data,
    const std::optional<std::string>& chat_data) {
    api::messages_editMessageWidgetData req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.public_data = public_data;
    req.chat_data = chat_data;
    co_return co_await api().messages().editMessageWidgetData(req);
}

awaitable<bool> TelegramClient::edit_inline_bot_message_widget_data(
    std::shared_ptr<api::IInputBotInlineMessageID> id,
    const std::optional<std::string>& public_data,
    const std::optional<std::string>& chat_data) {
    api::messages_editInlineBotMessageWidgetData req;
    req.id = std::move(id);
    req.public_data = public_data;
    req.chat_data = chat_data;
    co_return co_await api().messages().editInlineBotMessageWidgetData(req);
}

awaitable<bool> TelegramClient::edit_widget_data(
    int64_t widget_id, const std::string& public_data, std::optional<int32_t> cache_time) {
    api::messages_editWidgetData req;
    req.widget_id = widget_id;
    req.public_data = public_data;
    req.cache_time = cache_time;
    co_return co_await api().messages().editWidgetData(req);
}

awaitable<std::shared_ptr<api::Imessages_WidgetPublicData>> TelegramClient::get_widget_public_data(
    const std::string& peer, int32_t msg_id, int64_t hash) {
    api::messages_getWidgetPublicData req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.hash = hash;
    co_return co_await api().messages().getWidgetPublicData(req);
}

awaitable<bool> TelegramClient::invite_users_to_bot(
    const std::string& bot_peer, const std::vector<std::string>& user_peers) {
    api::messages_inviteUsersToBot req;
    req.bot = co_await resolve_input_user_async(bot_peer, "invite_users_to_bot");
    req.users.reserve(user_peers.size());
    for (const auto& up : user_peers) {
        req.users.push_back(co_await resolve_input_user_async(up, "invite_users_to_bot"));
    }
    co_return co_await api().messages().inviteUsersToBot(req);
}

awaitable<bool> TelegramClient::add_bot_username(const std::string& bot_peer, const std::string& username) {
    api::bots_addUsername req;
    req.bot = co_await resolve_input_user_async(bot_peer, "add_bot_username");
    req.username = username;
    co_return co_await api().bots().addUsername(req);
}

awaitable<bool> TelegramClient::remove_bot_username(const std::string& bot_peer, const std::string& username) {
    api::bots_removeUsername req;
    req.bot = co_await resolve_input_user_async(bot_peer, "remove_bot_username");
    req.username = username;
    co_return co_await api().bots().removeUsername(req);
}

awaitable<std::shared_ptr<api::IUser>> TelegramClient::set_bot_settings(
    const BotSettingsOptions& opts, const std::string& bot_peer) {
    api::bots_setBotSettings req;
    if (!bot_peer.empty()) {
        req.bot = co_await resolve_input_user_async(bot_peer, "set_bot_settings");
    }
    req.inline_mode = opts.inline_mode;
    req.inline_placeholder = opts.inline_placeholder;
    req.inline_geo = opts.inline_geo;
    req.inline_feedback = opts.inline_feedback;
    req.nochats = opts.nochats;
    req.chat_history = opts.chat_history;
    req.business = opts.business;
    req.can_manage_bots = opts.can_manage_bots;
    req.guestchat = opts.guestchat;
    req.guard = opts.guard;
    req.forum_view = opts.forum_view;
    req.forum_can_manage_topics = opts.forum_can_manage_topics;
    req.forum_sidebar = opts.forum_sidebar;
    req.bot_to_bot_communication_mode = opts.bot_to_bot_communication_mode;
    req.callback_mode = opts.callback_mode;
    co_return co_await api().bots().setBotSettings(req);
}

awaitable<bool> TelegramClient::set_custom_verification(
    const std::string& peer,
    bool enabled,
    const std::string& custom_description_html,
    const std::string& bot_peer) {
    api::bots_setCustomVerification req;
    req.enabled = enabled;
    if (!bot_peer.empty()) {
        req.bot = co_await resolve_input_user_async(bot_peer, "set_custom_verification");
    }
    req.peer = co_await resolve_peer_async(peer);
    if (!custom_description_html.empty()) {
        req.custom_description = make_text_with_entities_from_html(custom_description_html);
    }
    co_return co_await api().bots().setCustomVerification(req);
}

awaitable<std::shared_ptr<api::Imessages_BotWidgetQueryAnswer>> TelegramClient::get_profile_widget_query_answer(
    const std::string& bot_peer,
    std::shared_ptr<api::IWidgetQueryType> query_type,
    const std::vector<uint8_t>& data) {
    api::bots_getProfileWidgetQueryAnswer req;
    req.bot = co_await resolve_input_user_async(bot_peer, "get_profile_widget_query_answer");
    req.query_type = query_type ? std::move(query_type) : std::make_shared<api::widgetQueryTypeData>();
    req.data = data;
    co_return co_await api().bots().getProfileWidgetQueryAnswer(req);
}

awaitable<bool> TelegramClient::edit_profile_widget_data(
    const std::string& public_data, std::optional<int32_t> cache_time) {
    api::bots_editProfileWidgetData req;
    req.public_data = public_data;
    req.cache_time = cache_time;
    co_return co_await api().bots().editProfileWidgetData(req);
}

awaitable<bool> TelegramClient::edit_profile_widget_chat_data(
    const std::string& user_peer, const std::string& chat_data) {
    api::bots_editProfileWidgetChatData req;
    req.user_id = co_await resolve_input_user_async(user_peer, "edit_profile_widget_chat_data");
    req.chat_data = chat_data;
    co_return co_await api().bots().editProfileWidgetChatData(req);
}

awaitable<std::shared_ptr<api::Imessages_WidgetPublicData>> TelegramClient::get_profile_widget_public_data(
    const std::string& bot_peer, int64_t hash) {
    api::bots_getProfileWidgetPublicData req;
    req.bot = co_await resolve_input_user_async(bot_peer, "get_profile_widget_public_data");
    req.hash = hash;
    co_return co_await api().bots().getProfileWidgetPublicData(req);
}

// --- Layer 230-237: Currency rates, crypto onramp & onchain StarGifts ---

awaitable<std::shared_ptr<api::Ipayments_CurrencyRates>> TelegramClient::get_currency_rates() {
    api::payments_getCurrencyRates req;
    co_return co_await api().payments().getCurrencyRates(req);
}

awaitable<std::vector<std::shared_ptr<api::IOnrampProviderInfo>>> TelegramClient::get_onramp_providers(
    const std::string& crypto_currency) {
    api::payments_getOnrampProviders req;
    if (!crypto_currency.empty()) req.crypto_currency = crypto_currency;
    co_return co_await api().payments().getOnrampProviders(req);
}

awaitable<std::vector<std::string>> TelegramClient::get_onramp_base_currencies(
    const std::string& provider, const std::string& crypto_currency) {
    api::payments_getOnrampBaseCurrencies req;
    req.provider = provider;
    req.crypto_currency = crypto_currency;
    co_return co_await api().payments().getOnrampBaseCurrencies(req);
}

awaitable<std::shared_ptr<api::IOnrampAvailability>> TelegramClient::get_onramp_availability(
    const std::string& provider,
    const std::string& crypto_currency,
    const std::string& base_currency) {
    api::payments_getOnrampAvailability req;
    req.provider = provider;
    req.crypto_currency = crypto_currency;
    if (!base_currency.empty()) req.base_currency = base_currency;
    co_return co_await api().payments().getOnrampAvailability(req);
}

awaitable<std::shared_ptr<api::IOnrampLimits>> TelegramClient::get_onramp_limits(
    const std::string& provider,
    const std::string& crypto_currency,
    const std::string& base_currency,
    const std::string& payment_method) {
    api::payments_getOnrampLimits req;
    req.provider = provider;
    req.crypto_currency = crypto_currency;
    req.base_currency = base_currency;
    if (!payment_method.empty()) req.payment_method = payment_method;
    co_return co_await api().payments().getOnrampLimits(req);
}

awaitable<std::shared_ptr<api::IOnrampQuote>> TelegramClient::get_onramp_quote(
    const api::payments_getOnrampQuote& req) {
    co_return co_await api().payments().getOnrampQuote(req);
}

awaitable<std::shared_ptr<api::IOnrampSession>> TelegramClient::create_onramp_session(
    const api::payments_createOnrampSession& req) {
    co_return co_await api().payments().createOnrampSession(req);
}

awaitable<bool> TelegramClient::withdraw_star_gift(
    std::shared_ptr<api::IInputSavedStarGift> stargift,
    const std::vector<uint8_t>& tmp_password,
    bool keep_on_profile) {
    api::payments_withdrawStarGift req;
    req.keep_on_profile = keep_on_profile;
    req.stargift = std::move(stargift);
    req.tmp_password = tmp_password;
    co_return co_await api().payments().withdrawStarGift(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftDepositPayload>> TelegramClient::deposit_star_gift(
    const std::string& peer, const std::string& slug, bool hide_sender) {
    api::payments_depositStarGift req;
    req.hide_sender = hide_sender;
    req.peer = co_await resolve_peer_async(peer);
    req.slug = slug;
    co_return co_await api().payments().depositStarGift(req);
}

awaitable<bool> TelegramClient::display_star_gift(
    const std::string& slug, const std::string& peer) {
    api::payments_displayStarGift req;
    if (!peer.empty()) req.peer = co_await resolve_peer_async(peer);
    req.slug = slug;
    co_return co_await api().payments().displayStarGift(req);
}

awaitable<bool> TelegramClient::delete_star_gift(std::shared_ptr<api::IInputSavedStarGift> stargift) {
    api::payments_deleteStarGift req;
    req.stargift = std::move(stargift);
    co_return co_await api().payments().deleteStarGift(req);
}

awaitable<bool> TelegramClient::withdraw_stars_revenue_to_wallet(
    const std::string& peer,
    const std::vector<uint8_t>& tmp_password,
    std::optional<int64_t> amount,
    bool ton) {
    api::payments_withdrawStarsRevenueToWallet req;
    req.ton = ton;
    req.peer = co_await resolve_peer_async(peer);
    req.amount = amount;
    req.tmp_password = tmp_password;
    co_return co_await api().payments().withdrawStarsRevenueToWallet(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainSalePayload>> TelegramClient::buy_star_gift_onchain(
    const std::string& slug,
    int64_t expected_amount,
    const std::string& peer,
    const std::string& message_html,
    bool show_name) {
    api::payments_buyStarGiftOnchain req;
    req.show_name = show_name;
    req.slug = slug;
    req.expected_amount = expected_amount;
    if (!peer.empty()) req.peer = co_await resolve_peer_async(peer);
    if (!message_html.empty()) req.message = make_text_with_entities_from_html(message_html);
    co_return co_await api().payments().buyStarGiftOnchain(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainSalePayload>> TelegramClient::update_star_gift_onchain_price(
    const std::string& slug, int64_t amount) {
    api::payments_updateStarGiftOnchainPrice req;
    req.slug = slug;
    req.amount = amount;
    co_return co_await api().payments().updateStarGiftOnchainPrice(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainSalePayload>> TelegramClient::cancel_star_gift_onchain_sale(
    const std::string& slug) {
    api::payments_cancelStarGiftOnchainSale req;
    req.slug = slug;
    co_return co_await api().payments().cancelStarGiftOnchainSale(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainOfferTx>> TelegramClient::send_star_gift_onchain_offer(
    const std::string& slug, int64_t amount, int32_t duration) {
    api::payments_sendStarGiftOnchainOffer req;
    req.slug = slug;
    req.amount = amount;
    req.duration = duration;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_return co_await api().payments().sendStarGiftOnchainOffer(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainOfferTx>> TelegramClient::accept_star_gift_onchain_offer(
    int32_t offer_msg_id) {
    api::payments_acceptStarGiftOnchainOffer req;
    req.offer_msg_id = offer_msg_id;
    co_return co_await api().payments().acceptStarGiftOnchainOffer(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::decline_star_gift_onchain_offer(
    int32_t offer_msg_id) {
    api::payments_declineStarGiftOnchainOffer req;
    req.offer_msg_id = offer_msg_id;
    co_return co_await api().payments().declineStarGiftOnchainOffer(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftOnchainOfferTx>> TelegramClient::cancel_star_gift_onchain_offer(
    int32_t offer_msg_id) {
    api::payments_cancelStarGiftOnchainOffer req;
    req.offer_msg_id = offer_msg_id;
    co_return co_await api().payments().cancelStarGiftOnchainOffer(req);
}

awaitable<std::shared_ptr<api::Ipayments_ResaleStarGifts>> TelegramClient::get_resale_star_gifts_merged(
    const std::vector<int64_t>& gift_ids,
    const std::string& query,
    const std::string& offset,
    int32_t limit,
    bool sort_by_price,
    bool sort_by_num,
    bool sort_desc,
    bool stars_only,
    bool ton_only) {
    api::payments_getResaleStarGiftsMerged req;
    req.sort_by_price = sort_by_price;
    req.sort_by_num = sort_by_num;
    req.sort_desc = sort_desc;
    req.stars_only = stars_only;
    req.ton_only = ton_only;
    req.gift_ids = gift_ids;
    if (!query.empty()) req.query = query;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().payments().getResaleStarGiftsMerged(req);
}

// --- Layer 230-237: TON Wallet, TON Connect, Staking & Toncenter ---

awaitable<std::shared_ptr<api::Itoncenter_ApiResponse>> TelegramClient::toncenter_request(
    const std::string& endpoint,
    bool post,
    const std::string& query,
    const std::string& payload) {
    api::toncenter_performApiRequest req;
    req.post = post;
    req.endpoint = endpoint;
    if (!query.empty()) req.query = query;
    if (!payload.empty()) req.payload = payload;
    co_return co_await api().toncenter().performApiRequest(req);
}

awaitable<std::shared_ptr<api::Itoncenter_StreamingUrl>> TelegramClient::toncenter_streaming_url() {
    api::toncenter_getStreamingUrl req;
    co_return co_await api().toncenter().getStreamingUrl(req);
}

awaitable<std::shared_ptr<api::IWalletState>> TelegramClient::get_wallet_state() {
    api::wallet_getState req;
    co_return co_await api().wallet().getState(req);
}

awaitable<std::shared_ptr<api::Iwallet_UserAddresses>> TelegramClient::get_wallet_user_addresses(
    const std::vector<std::string>& user_peers,
    const std::vector<std::string>& addresses,
    bool force) {
    api::wallet_getUserAddresses req;
    req.force = force;
    req.id.reserve(user_peers.size());
    for (const auto& up : user_peers) {
        req.id.push_back(co_await resolve_input_user_async(up, "get_wallet_user_addresses"));
    }
    req.addresses = addresses;
    co_return co_await api().wallet().getUserAddresses(req);
}

awaitable<std::shared_ptr<api::Iwallet_Transactions>> TelegramClient::get_wallet_transactions(
    const std::string& offset, int32_t limit, bool inbound, bool outbound) {
    api::wallet_getTransactions req;
    req.inbound = inbound;
    req.outbound = outbound;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().wallet().getTransactions(req);
}

awaitable<std::shared_ptr<api::Iwallet_Transactions>> TelegramClient::get_wallet_transactions_by_ids(
    const std::vector<std::string>& ids) {
    api::wallet_getTransactionsByIDs req;
    req.id = ids;
    co_return co_await api().wallet().getTransactionsByIDs(req);
}

awaitable<std::shared_ptr<api::Iwallet_Transactions>> TelegramClient::get_wallet_transactions_by_msg_hash(
    const std::vector<std::string>& msg_hashes) {
    api::wallet_getTransactionsByMsgHash req;
    req.msg_hash = msg_hashes;
    co_return co_await api().wallet().getTransactionsByMsgHash(req);
}

awaitable<std::shared_ptr<api::Iwallet_ExistingBalance>> TelegramClient::get_wallet_existing_balance() {
    api::wallet_getExistingWaltBalance req;
    co_return co_await api().wallet().getExistingWaltBalance(req);
}

awaitable<std::shared_ptr<api::Iwallet_NftItems>> TelegramClient::get_wallet_nfts(
    const std::string& offset, int32_t limit) {
    api::wallet_getNfts req;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().wallet().getNfts(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::wallet_send_transfer(
    const std::string& to_user_peer,
    const std::vector<uint8_t>& data_normal,
    const std::optional<std::vector<uint8_t>>& data_gasless) {
    api::wallet_sendTransfer req;
    req.user_id = co_await resolve_input_user_async(to_user_peer, "wallet_send_transfer");
    req.data_normal = data_normal;
    req.data_gasless = data_gasless;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_return co_await api().wallet().sendTransfer(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_wallet_gasless_info() {
    api::wallet_getGaslessInfo req;
    co_return co_await api().wallet().getGaslessInfo(req);
}

awaitable<std::shared_ptr<api::Iwallet_StakingInfo>> TelegramClient::get_wallet_staking_info() {
    api::wallet_getStakingInfo req;
    co_return co_await api().wallet().getStakingInfo(req);
}

awaitable<std::shared_ptr<api::Iwallet_StakingPrepared>> TelegramClient::wallet_stake(
    int64_t amount, bool stake_all) {
    api::wallet_stake req;
    req.stake_all = stake_all;
    req.amount = amount;
    co_return co_await api().wallet().stake(req);
}

awaitable<std::shared_ptr<api::Iwallet_StakingPrepared>> TelegramClient::wallet_unstake(
    int64_t amount, bool withdraw_all) {
    api::wallet_unstake req;
    req.withdraw_all = withdraw_all;
    req.amount = amount;
    co_return co_await api().wallet().unstake(req);
}

awaitable<std::shared_ptr<api::Iwallet_Card>> TelegramClient::wallet_set_card_stickers(
    const std::vector<std::shared_ptr<api::IInputWalletCardSticker>>& stickers,
    const std::string& bg_nft_address) {
    api::wallet_setCardStickers req;
    req.stickers = stickers;
    if (!bg_nft_address.empty()) req.bg_nft_address = bg_nft_address;
    co_return co_await api().wallet().setCardStickers(req);
}

awaitable<std::shared_ptr<api::ITonConnectSession>> TelegramClient::ton_connect_create_session(
    const std::string& dapp_client_id, const std::string& manifest_url) {
    api::wallet_tonConnectCreateSession req;
    req.dapp_client_id = dapp_client_id;
    req.manifest_url = manifest_url;
    co_return co_await api().wallet().tonConnectCreateSession(req);
}

awaitable<std::shared_ptr<api::Iwallet_TonConnectSessions>> TelegramClient::ton_connect_get_sessions() {
    api::wallet_tonConnectGetSessions req;
    co_return co_await api().wallet().tonConnectGetSessions(req);
}

awaitable<std::shared_ptr<api::Iwallet_TonConnectPending>> TelegramClient::ton_connect_get_pending(
    const std::string& dapp_client_id, std::optional<int64_t> session_id) {
    api::wallet_tonConnectGetPending req;
    if (!dapp_client_id.empty()) req.dapp_client_id = dapp_client_id;
    req.session_id = session_id;
    co_return co_await api().wallet().tonConnectGetPending(req);
}

awaitable<bool> TelegramClient::ton_connect_close_session(
    int64_t session_id, const std::optional<std::vector<uint8_t>>& body) {
    api::wallet_tonConnectCloseSession req;
    req.session_id = session_id;
    req.body = body;
    co_return co_await api().wallet().tonConnectCloseSession(req);
}

// --- Layer 230-237: Channels Feed & For You Feed ---

awaitable<std::shared_ptr<api::Ifeed_FeedMessages>> TelegramClient::get_feed(
    int32_t filter_id,
    int32_t limit,
    int32_t add_offset,
    int64_t hash,
    std::shared_ptr<api::IFeedPosition> offset_position) {
    api::feed_getFeed req;
    req.filter_id = filter_id;
    req.limit = limit;
    req.add_offset = add_offset;
    req.hash = hash;
    if (offset_position) req.offset_position = std::move(offset_position);
    co_return co_await api().feed().getFeed(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::read_feed(
    int32_t filter_id, std::shared_ptr<api::IFeedPosition> max_position) {
    api::feed_readFeed req;
    req.filter_id = filter_id;
    req.max_position = std::move(max_position);
    co_return co_await api().feed().readFeed(req);
}

awaitable<std::shared_ptr<api::Ifeed_ForYouFeed>> TelegramClient::get_for_you_feed(
    const std::string& query, int32_t limit, bool refresh) {
    api::feed_getForYou req;
    req.refresh = refresh;
    if (!query.empty()) req.query = query;
    req.limit = limit;
    co_return co_await api().feed().getForYou(req);
}

awaitable<std::shared_ptr<api::Ifeed_InterestCategories>> TelegramClient::get_feed_interest_categories(
    int64_t hash) {
    api::feed_getInterestCategories req;
    req.hash = hash;
    co_return co_await api().feed().getInterestCategories(req);
}

awaitable<bool> TelegramClient::set_feed_interest_categories(const std::vector<int32_t>& category_ids) {
    api::feed_setInterestCategories req;
    req.category_ids = category_ids;
    co_return co_await api().feed().setInterestCategories(req);
}

awaitable<bool> TelegramClient::like_feed_post(const std::string& peer, int32_t msg_id) {
    api::feed_likePost req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    co_return co_await api().feed().likePost(req);
}

awaitable<bool> TelegramClient::dislike_feed_post(const std::string& peer, int32_t msg_id) {
    api::feed_dislikePost req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    co_return co_await api().feed().dislikePost(req);
}

awaitable<std::shared_ptr<api::Imessages_SponsoredMessages>> TelegramClient::get_feed_sponsored_messages(
    bool for_you) {
    api::feed_getSponsoredMessages req;
    req.for_you = for_you;
    co_return co_await api().feed().getSponsoredMessages(req);
}

awaitable<std::shared_ptr<api::IFeedSettings>> TelegramClient::get_feed_settings() {
    api::feed_getSettings req;
    co_return co_await api().feed().getSettings(req);
}

awaitable<std::shared_ptr<api::IFeedSettings>> TelegramClient::set_feed_selected_tab(bool open_added) {
    api::feed_setSelectedTab req;
    req.open_added = open_added;
    co_return co_await api().feed().setSelectedTab(req);
}

awaitable<std::shared_ptr<api::IFeedSettings>> TelegramClient::set_feed_expanded_view(bool expanded_view) {
    api::feed_setExpandedView req;
    req.expanded_view = expanded_view;
    co_return co_await api().feed().setExpandedView(req);
}

awaitable<std::shared_ptr<api::IFeedSettings>> TelegramClient::set_feed_for_you_settings(
    const std::optional<std::string>& translate_to_lang,
    const std::optional<std::vector<std::string>>& do_not_translate_langs) {
    api::feed_setForYouSettings req;
    req.translate_to_lang = translate_to_lang;
    req.do_not_translate_langs = do_not_translate_langs;
    co_return co_await api().feed().setForYouSettings(req);
}

awaitable<std::shared_ptr<api::Imessages_TranslatedText>> TelegramClient::feed_translate_posts(
    const std::vector<std::shared_ptr<api::IInputFeedPost>>& posts,
    const std::string& to_lang) {
    api::feed_translatePosts req;
    req.posts = posts;
    req.to_lang = to_lang;
    co_return co_await api().feed().translatePosts(req);
}

awaitable<std::shared_ptr<api::Ifeed_HiddenChannels>> TelegramClient::get_feed_hidden_channels(
    const std::string& query, const std::string& offset, int32_t limit) {
    api::feed_getHiddenChannels req;
    if (!query.empty()) req.query = query;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().feed().getHiddenChannels(req);
}

awaitable<bool> TelegramClient::set_feed_channel_hidden(
    const std::string& channel_peer, bool hidden) {
    api::feed_setChannelHidden req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "set_feed_channel_hidden");
    req.hidden = hidden;
    co_return co_await api().feed().setChannelHidden(req);
}

awaitable<std::vector<std::shared_ptr<api::IInputPeer>>> TelegramClient::resolve_peers_async(
    const std::vector<std::string>& peers) {
    std::vector<std::shared_ptr<api::IInputPeer>> out;
    out.reserve(peers.size());
    for (const auto& p : peers) {
        out.push_back(co_await resolve_peer_async(p));
    }
    co_return out;
}

awaitable<std::vector<std::shared_ptr<api::IInputUser>>> TelegramClient::resolve_input_users_async(
    const std::vector<std::string>& peers, const char* caller) {
    std::vector<std::shared_ptr<api::IInputUser>> out;
    out.reserve(peers.size());
    for (const auto& p : peers) {
        out.push_back(co_await resolve_input_user_async(p, caller));
    }
    co_return out;
}

awaitable<std::shared_ptr<api::IInputCheckPasswordSRP>> TelegramClient::build_srp_password_async(
    const std::string& password) {
    api::account_getPassword pw_req;
    auto acc_pw = std::dynamic_pointer_cast<api::account_password>(
        co_await api().account().getPassword(pw_req));
    if (!acc_pw || !acc_pw->current_algo.has_value() || !acc_pw->srp_B.has_value() ||
        !acc_pw->srp_id.has_value()) {
        throw std::runtime_error("account.password missing SRP parameters");
    }
    auto kdf = std::dynamic_pointer_cast<
        api::passwordKdfAlgoSHA256SHA256PBKDF2HMACSHA512iter100000SHA256ModPow>(*acc_pw->current_algo);
    if (!kdf) {
        throw std::runtime_error("Unsupported Telegram password KDF algorithm");
    }
    auth::SrpInput srp_in;
    srp_in.algo.salt1 = kdf->salt1;
    srp_in.algo.salt2 = kdf->salt2;
    srp_in.algo.g = kdf->g;
    srp_in.algo.p = kdf->p;
    srp_in.srp_B = *acc_pw->srp_B;
    srp_in.srp_id = *acc_pw->srp_id;
    auto srp_res = auth::SrpCalculator::calculate(srp_in, password);

    auto input_srp = std::make_shared<api::inputCheckPasswordSRP>();
    input_srp->srp_id = srp_res.srp_id;
    input_srp->A = std::move(srp_res.A);
    input_srp->M1 = std::move(srp_res.M1);
    co_return input_srp;
}

awaitable<std::shared_ptr<api::ILangPackDifference>> TelegramClient::get_lang_pack(
    const std::string& lang_pack, const std::string& lang_code) {
    api::langpack_getLangPack req;
    req.lang_pack = lang_pack;
    req.lang_code = lang_code;
    co_return co_await api().langpack().getLangPack(req);
}

awaitable<std::vector<std::shared_ptr<api::ILangPackString>>> TelegramClient::get_lang_pack_strings(
    const std::string& lang_pack,
    const std::string& lang_code,
    const std::vector<std::string>& keys) {
    api::langpack_getStrings req;
    req.lang_pack = lang_pack;
    req.lang_code = lang_code;
    req.keys = keys;
    co_return co_await api().langpack().getStrings(req);
}

awaitable<std::shared_ptr<api::ILangPackDifference>> TelegramClient::get_lang_pack_difference(
    const std::string& lang_pack, const std::string& lang_code, int32_t from_version) {
    api::langpack_getDifference req;
    req.lang_pack = lang_pack;
    req.lang_code = lang_code;
    req.from_version = from_version;
    co_return co_await api().langpack().getDifference(req);
}

awaitable<std::vector<std::shared_ptr<api::ILangPackLanguage>>>
TelegramClient::get_lang_pack_languages(const std::string& lang_pack) {
    api::langpack_getLanguages req;
    req.lang_pack = lang_pack;
    co_return co_await api().langpack().getLanguages(req);
}

awaitable<std::shared_ptr<api::ILangPackLanguage>> TelegramClient::get_lang_pack_language(
    const std::string& lang_pack, const std::string& lang_code) {
    api::langpack_getLanguage req;
    req.lang_pack = lang_pack;
    req.lang_code = lang_code;
    co_return co_await api().langpack().getLanguage(req);
}

awaitable<std::shared_ptr<api::Ichatlists_ExportedChatlistInvite>>
TelegramClient::export_chatlist_invite(
    int32_t filter_id, const std::string& title, const std::vector<std::string>& peers) {
    api::chatlists_exportChatlistInvite req;
    req.chatlist = make_input_chatlist(filter_id);
    req.title = title;
    req.peers = co_await resolve_peers_async(peers);
    co_return co_await api().chatlists().exportChatlistInvite(req);
}

awaitable<bool> TelegramClient::delete_exported_chatlist_invite(
    int32_t filter_id, const std::string& slug) {
    api::chatlists_deleteExportedInvite req;
    req.chatlist = make_input_chatlist(filter_id);
    req.slug = slug;
    co_return co_await api().chatlists().deleteExportedInvite(req);
}

awaitable<std::shared_ptr<api::IExportedChatlistInvite>>
TelegramClient::edit_exported_chatlist_invite(
    int32_t filter_id,
    const std::string& slug,
    const std::optional<std::string>& title,
    const std::optional<std::vector<std::string>>& peers) {
    api::chatlists_editExportedInvite req;
    req.chatlist = make_input_chatlist(filter_id);
    req.slug = slug;
    req.title = title;
    if (peers.has_value()) {
        req.peers = co_await resolve_peers_async(*peers);
    }
    co_return co_await api().chatlists().editExportedInvite(req);
}

awaitable<std::shared_ptr<api::Ichatlists_ExportedInvites>>
TelegramClient::get_exported_chatlist_invites(int32_t filter_id) {
    api::chatlists_getExportedInvites req;
    req.chatlist = make_input_chatlist(filter_id);
    co_return co_await api().chatlists().getExportedInvites(req);
}

awaitable<std::shared_ptr<api::Ichatlists_ChatlistInvite>> TelegramClient::check_chatlist_invite(
    const std::string& slug) {
    api::chatlists_checkChatlistInvite req;
    req.slug = slug;
    co_return co_await api().chatlists().checkChatlistInvite(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::join_chatlist_invite(
    const std::string& slug, const std::vector<std::string>& peers) {
    api::chatlists_joinChatlistInvite req;
    req.slug = slug;
    req.peers = co_await resolve_peers_async(peers);
    co_return co_await api().chatlists().joinChatlistInvite(req);
}

awaitable<std::shared_ptr<api::Ichatlists_ChatlistUpdates>> TelegramClient::get_chatlist_updates(
    int32_t filter_id) {
    api::chatlists_getChatlistUpdates req;
    req.chatlist = make_input_chatlist(filter_id);
    co_return co_await api().chatlists().getChatlistUpdates(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::join_chatlist_updates(
    int32_t filter_id, const std::vector<std::string>& peers) {
    api::chatlists_joinChatlistUpdates req;
    req.chatlist = make_input_chatlist(filter_id);
    req.peers = co_await resolve_peers_async(peers);
    co_return co_await api().chatlists().joinChatlistUpdates(req);
}

awaitable<bool> TelegramClient::hide_chatlist_updates(int32_t filter_id) {
    api::chatlists_hideChatlistUpdates req;
    req.chatlist = make_input_chatlist(filter_id);
    co_return co_await api().chatlists().hideChatlistUpdates(req);
}

awaitable<std::vector<std::shared_ptr<api::IPeer>>> TelegramClient::get_leave_chatlist_suggestions(
    int32_t filter_id) {
    api::chatlists_getLeaveChatlistSuggestions req;
    req.chatlist = make_input_chatlist(filter_id);
    co_return co_await api().chatlists().getLeaveChatlistSuggestions(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::leave_chatlist(
    int32_t filter_id, const std::vector<std::string>& peers) {
    api::chatlists_leaveChatlist req;
    req.chatlist = make_input_chatlist(filter_id);
    req.peers = co_await resolve_peers_async(peers);
    co_return co_await api().chatlists().leaveChatlist(req);
}

awaitable<std::shared_ptr<api::Ifragment_CollectibleInfo>>
TelegramClient::get_fragment_collectible_info(const std::string& username_or_phone) {
    api::fragment_getCollectibleInfo req;
    req.collectible = make_input_collectible(username_or_phone);
    co_return co_await api().fragment().getCollectibleInfo(req);
}

awaitable<std::shared_ptr<api::IAiComposeTone>> TelegramClient::create_ai_compose_tone(
    const std::string& title,
    const std::string& prompt,
    int64_t emoji_id,
    bool display_author) {
    api::aicompose_createTone req;
    req.display_author = display_author;
    req.emoji_id = emoji_id;
    req.title = title;
    req.prompt = prompt;
    co_return co_await api().aicompose().createTone(req);
}

awaitable<std::shared_ptr<api::IAiComposeTone>> TelegramClient::update_ai_compose_tone(
    const std::shared_ptr<api::IInputAiComposeTone>& tone,
    const std::optional<bool>& display_author,
    const std::optional<int64_t>& emoji_id,
    const std::optional<std::string>& title,
    const std::optional<std::string>& prompt) {
    api::aicompose_updateTone req;
    req.tone = tone;
    req.display_author = display_author;
    req.emoji_id = emoji_id;
    req.title = title;
    req.prompt = prompt;
    co_return co_await api().aicompose().updateTone(req);
}

awaitable<bool> TelegramClient::save_ai_compose_tone(
    const std::shared_ptr<api::IInputAiComposeTone>& tone, bool unsave) {
    api::aicompose_saveTone req;
    req.tone = tone;
    req.unsave = unsave;
    co_return co_await api().aicompose().saveTone(req);
}

awaitable<bool> TelegramClient::delete_ai_compose_tone(
    const std::shared_ptr<api::IInputAiComposeTone>& tone) {
    api::aicompose_deleteTone req;
    req.tone = tone;
    co_return co_await api().aicompose().deleteTone(req);
}

awaitable<std::shared_ptr<api::Iaicompose_Tones>> TelegramClient::get_ai_compose_tone(
    const std::shared_ptr<api::IInputAiComposeTone>& tone) {
    api::aicompose_getTone req;
    req.tone = tone;
    co_return co_await api().aicompose().getTone(req);
}

awaitable<std::shared_ptr<api::Iaicompose_Tones>> TelegramClient::get_ai_compose_tones(int64_t hash) {
    api::aicompose_getTones req;
    req.hash = hash;
    co_return co_await api().aicompose().getTones(req);
}

awaitable<std::shared_ptr<api::IAiComposeToneExample>> TelegramClient::get_ai_compose_tone_example(
    const std::shared_ptr<api::IInputAiComposeTone>& tone, int32_t num) {
    api::aicompose_getToneExample req;
    req.tone = tone;
    req.num = num;
    co_return co_await api().aicompose().getToneExample(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::create_community(
    const std::string& title,
    const std::string& peer,
    const std::optional<std::string>& about,
    bool hidden) {
    api::communities_create req;
    req.hidden = hidden;
    req.title = title;
    req.about = about;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().communities().create(req);
}

awaitable<bool> TelegramClient::toggle_community_peer_link(
    const std::string& community_peer,
    const std::string& peer,
    bool visible,
    bool hidden,
    bool deleted) {
    api::communities_togglePeerLink req;
    req.visible = visible;
    req.hidden = hidden;
    req.deleted = deleted;
    req.community = co_await resolve_input_channel_async(community_peer, "toggle_community_peer_link");
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().communities().togglePeerLink(req);
}

awaitable<std::shared_ptr<api::Imessages_Chats>> TelegramClient::get_joined_communities() {
    api::communities_getJoinedCommunities req;
    co_return co_await api().communities().getJoinedCommunities(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_community_collapsed_in_dialogs(
    const std::string& community_peer, bool collapsed) {
    api::communities_toggleCommunityCollapsedInDialogs req;
    req.collapsed = collapsed;
    req.community = co_await resolve_input_channel_async(
        community_peer, "toggle_community_collapsed_in_dialogs");
    co_return co_await api().communities().toggleCommunityCollapsedInDialogs(req);
}

awaitable<std::shared_ptr<api::Icommunities_PeerLinkRequests>>
TelegramClient::get_community_peer_link_requests(
    const std::string& community_peer, const std::string& offset, int32_t limit) {
    api::communities_getPeerLinkRequests req;
    req.community = co_await resolve_input_channel_async(
        community_peer, "get_community_peer_link_requests");
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().communities().getPeerLinkRequests(req);
}

awaitable<bool> TelegramClient::toggle_community_peer_link_request_approval(
    const std::string& community_peer, const std::string& peer, bool reject) {
    api::communities_togglePeerLinkRequestApproval req;
    req.reject = reject;
    req.community = co_await resolve_input_channel_async(
        community_peer, "toggle_community_peer_link_request_approval");
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().communities().togglePeerLinkRequestApproval(req);
}

awaitable<bool> TelegramClient::toggle_all_community_peer_link_request_approval(
    const std::string& community_peer, bool reject) {
    api::communities_toggleAllPeerLinkRequestApproval req;
    req.reject = reject;
    req.community = co_await resolve_input_channel_async(
        community_peer, "toggle_all_community_peer_link_request_approval");
    co_return co_await api().communities().toggleAllPeerLinkRequestApproval(req);
}

awaitable<bool> TelegramClient::toggle_community_participant_banned(
    const std::string& community_peer, const std::string& participant_peer, bool unban) {
    api::communities_toggleParticipantBanned req;
    req.unban = unban;
    req.community = co_await resolve_input_channel_async(
        community_peer, "toggle_community_participant_banned");
    req.participant = co_await resolve_peer_async(participant_peer);
    co_return co_await api().communities().toggleParticipantBanned(req);
}

awaitable<std::shared_ptr<api::Icommunities_ParticipantJoinedChats>>
TelegramClient::get_community_participant_joined_chats(
    const std::string& community_peer, const std::string& participant_peer) {
    api::communities_getParticipantJoinedChats req;
    req.community = co_await resolve_input_channel_async(
        community_peer, "get_community_participant_joined_chats");
    req.participant = co_await resolve_peer_async(participant_peer);
    co_return co_await api().communities().getParticipantJoinedChats(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_ephemeral_message(
    const std::string& receiver_peer,
    const std::string& message,
    const MessageSendOptions& opts,
    const std::optional<std::string>& chat_peer,
    std::shared_ptr<api::IInputMedia> media,
    std::shared_ptr<api::IInputRichMessage> rich_message,
    bool welcome,
    bool anchor,
    std::optional<int64_t> query_id,
    std::shared_ptr<api::IInputReplyTo> reply_to) {
    api::ephemeral_sendMessage req;
    req.invert_media = opts.invert_media;
    req.welcome = welcome;
    req.anchor = anchor;
    req.noforwards = opts.noforwards;
    if (chat_peer.has_value() && !chat_peer->empty()) {
        req.peer = co_await resolve_peer_async(*chat_peer);
    }
    req.receiver_id = co_await resolve_input_user_async(receiver_peer, "send_ephemeral_message");
    req.query_id = query_id;
    populate_text_and_entities(message, opts, req.message, req.entities);
    if (media) req.media = std::move(media);
    if (auto markup = build_inline_markup(opts.keyboard)) {
        req.reply_markup = std::move(markup);
    }
    if (rich_message) req.rich_message = std::move(rich_message);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    if (reply_to) req.reply_to = std::move(reply_to);
    co_return co_await api().ephemeral().sendMessage(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_ephemeral_message(
    const std::string& receiver_peer,
    int32_t msg_id,
    const std::optional<std::string>& message,
    const MessageSendOptions& opts,
    const std::optional<std::string>& chat_peer,
    std::shared_ptr<api::IInputMedia> media,
    std::shared_ptr<api::IInputRichMessage> rich_message,
    bool welcome) {
    api::ephemeral_editMessage req;
    req.invert_media = opts.invert_media;
    req.welcome = welcome;
    if (chat_peer.has_value() && !chat_peer->empty()) {
        req.peer = co_await resolve_peer_async(*chat_peer);
    }
    req.receiver_id = co_await resolve_input_user_async(receiver_peer, "edit_ephemeral_message");
    req.id = msg_id;
    if (message.has_value()) {
        populate_text_and_entities(*message, opts, req.message, req.entities);
    }
    if (media) req.media = std::move(media);
    if (auto markup = build_inline_markup(opts.keyboard)) {
        req.reply_markup = std::move(markup);
    }
    if (rich_message) req.rich_message = std::move(rich_message);
    co_return co_await api().ephemeral().editMessage(req);
}

awaitable<bool> TelegramClient::delete_ephemeral_message(
    const std::string& receiver_peer, int32_t msg_id, const std::optional<std::string>& chat_peer) {
    api::ephemeral_deleteMessage req;
    if (chat_peer.has_value() && !chat_peer->empty()) {
        req.peer = co_await resolve_peer_async(*chat_peer);
    }
    req.receiver_id = co_await resolve_input_user_async(receiver_peer, "delete_ephemeral_message");
    req.id = msg_id;
    co_return co_await api().ephemeral().deleteMessage(req);
}

awaitable<std::shared_ptr<api::IReportResult>> TelegramClient::report_ephemeral_message(
    const std::string& peer,
    int32_t msg_id,
    const std::vector<uint8_t>& option,
    const std::string& message) {
    api::ephemeral_reportMessage req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.option = option;
    req.message = message;
    co_return co_await api().ephemeral().reportMessage(req);
}

awaitable<std::shared_ptr<api::Imessages_BotCallbackAnswer>>
TelegramClient::get_ephemeral_callback_answer(
    const std::string& peer, int32_t msg_id, const std::optional<std::vector<uint8_t>>& data) {
    api::ephemeral_getCallbackAnswer req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.data = data;
    co_return co_await api().ephemeral().getCallbackAnswer(req);
}

awaitable<bool> TelegramClient::delete_ephemeral_welcome_message(
    const std::string& peer, int32_t msg_id) {
    api::ephemeral_deleteWelcomeMessage req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    co_return co_await api().ephemeral().deleteWelcomeMessage(req);
}

awaitable<bool> TelegramClient::delete_all_ephemeral_welcome_messages(const std::string& peer) {
    api::ephemeral_deleteAllWelcomeMessages req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().ephemeral().deleteAllWelcomeMessages(req);
}

awaitable<std::shared_ptr<api::Iephemeral_WelcomeMessages>>
TelegramClient::get_ephemeral_welcome_messages(const std::string& peer, int64_t hash) {
    api::ephemeral_getWelcomeMessages req;
    req.peer = co_await resolve_peer_async(peer);
    req.hash = hash;
    co_return co_await api().ephemeral().getWelcomeMessages(req);
}

awaitable<bool> TelegramClient::set_user_secure_value_errors(
    const std::string& user_peer,
    const std::vector<std::shared_ptr<api::ISecureValueError>>& errors) {
    api::users_setSecureValueErrors req;
    req.id = co_await resolve_input_user_async(user_peer, "set_user_secure_value_errors");
    req.errors = errors;
    co_return co_await api().users().setSecureValueErrors(req);
}

awaitable<std::vector<std::shared_ptr<api::IRequirementToContact>>>
TelegramClient::get_requirements_to_contact(const std::vector<std::string>& user_peers) {
    api::users_getRequirementsToContact req;
    req.id = co_await resolve_input_users_async(user_peers, "get_requirements_to_contact");
    co_return co_await api().users().getRequirementsToContact(req);
}

awaitable<std::shared_ptr<api::Iusers_SavedMusic>> TelegramClient::get_user_saved_music(
    const std::string& user_peer, int32_t offset, int32_t limit, int64_t hash) {
    api::users_getSavedMusic req;
    req.id = co_await resolve_input_user_async(user_peer, "get_user_saved_music");
    req.offset = offset;
    req.limit = limit;
    req.hash = hash;
    co_return co_await api().users().getSavedMusic(req);
}

awaitable<std::shared_ptr<api::Iusers_SavedMusic>> TelegramClient::get_user_saved_music_by_id(
    const std::string& user_peer,
    const std::vector<std::shared_ptr<api::IDocument>>& documents) {
    api::users_getSavedMusicByID req;
    req.id = co_await resolve_input_user_async(user_peer, "get_user_saved_music_by_id");
    req.documents.reserve(documents.size());
    for (const auto& doc : documents) {
        req.documents.push_back(make_input_document(doc, "get_user_saved_music_by_id"));
    }
    co_return co_await api().users().getSavedMusicByID(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::suggest_user_birthday(
    const std::string& user_peer, int32_t day, int32_t month, std::optional<int32_t> year) {
    api::users_suggestBirthday req;
    req.id = co_await resolve_input_user_async(user_peer, "suggest_user_birthday");
    auto bday = std::make_shared<api::birthday>();
    bday->day = day;
    bday->month = month;
    bday->year = year;
    req.birthday = std::move(bday);
    co_return co_await api().users().suggestBirthday(req);
}

awaitable<std::shared_ptr<api::Iphotos_Photo>> TelegramClient::update_profile_photo(
    const std::shared_ptr<api::IPhoto>& photo,
    bool fallback,
    const std::optional<std::string>& bot_peer) {
    api::photos_updateProfilePhoto req;
    req.fallback = fallback;
    if (bot_peer.has_value() && !bot_peer->empty()) {
        req.bot = co_await resolve_input_user_async(*bot_peer, "update_profile_photo");
    }
    req.id = make_input_photo(photo, "update_profile_photo");
    co_return co_await api().photos().updateProfilePhoto(req);
}

awaitable<std::shared_ptr<api::Iphotos_Photo>> TelegramClient::upload_contact_profile_photo(
    const std::string& user_peer, const std::string& file_path, bool suggest, bool save) {
    api::photos_uploadContactProfilePhoto req;
    req.suggest = suggest;
    req.save = save;
    req.user_id = co_await resolve_input_user_async(user_peer, "upload_contact_profile_photo");
    req.file = co_await upload_file(file_path);
    co_return co_await api().photos().uploadContactProfilePhoto(req);
}

awaitable<std::shared_ptr<api::Imessages_StickerSet>> TelegramClient::create_sticker_set(
    const std::string& user_peer,
    const std::string& title,
    const std::string& short_name,
    const std::vector<std::shared_ptr<api::IInputStickerSetItem>>& stickers,
    bool masks,
    bool emojis,
    bool text_color,
    const std::shared_ptr<api::IDocument>& thumb,
    const std::optional<std::string>& software) {
    api::stickers_createStickerSet req;
    req.masks = masks;
    req.emojis = emojis;
    req.text_color = text_color;
    req.user_id = co_await resolve_input_user_async(user_peer, "create_sticker_set");
    req.title = title;
    req.short_name = short_name;
    if (thumb) {
        req.thumb = make_input_document(thumb, "create_sticker_set");
    }
    req.stickers = stickers;
    req.software = software;
    co_return co_await api().stickers().createStickerSet(req);
}

awaitable<std::shared_ptr<api::Imessages_StickerSet>> TelegramClient::add_sticker_to_set(
    const std::string& short_name, const std::shared_ptr<api::IInputStickerSetItem>& sticker) {
    api::stickers_addStickerToSet req;
    req.stickerset = make_input_sticker_set(short_name);
    req.sticker = sticker;
    co_return co_await api().stickers().addStickerToSet(req);
}

awaitable<std::shared_ptr<api::Imessages_StickerSet>> TelegramClient::remove_sticker_from_set(
    const std::shared_ptr<api::IDocument>& sticker) {
    api::stickers_removeStickerFromSet req;
    req.sticker = make_input_document(sticker, "remove_sticker_from_set");
    co_return co_await api().stickers().removeStickerFromSet(req);
}

awaitable<std::shared_ptr<api::Imessages_StickerSet>> TelegramClient::change_sticker_position(
    const std::shared_ptr<api::IDocument>& sticker, int32_t position) {
    api::stickers_changeStickerPosition req;
    req.sticker = make_input_document(sticker, "change_sticker_position");
    req.position = position;
    co_return co_await api().stickers().changeStickerPosition(req);
}

awaitable<std::shared_ptr<api::Imessages_StickerSet>> TelegramClient::set_sticker_set_thumb(
    const std::string& short_name,
    const std::shared_ptr<api::IDocument>& thumb,
    std::optional<int64_t> thumb_document_id) {
    api::stickers_setStickerSetThumb req;
    req.stickerset = make_input_sticker_set(short_name);
    if (thumb) {
        req.thumb = make_input_document(thumb, "set_sticker_set_thumb");
    }
    req.thumb_document_id = thumb_document_id;
    co_return co_await api().stickers().setStickerSetThumb(req);
}

awaitable<bool> TelegramClient::check_sticker_short_name(const std::string& short_name) {
    api::stickers_checkShortName req;
    req.short_name = short_name;
    co_return co_await api().stickers().checkShortName(req);
}

awaitable<std::shared_ptr<api::Istickers_SuggestedShortName>>
TelegramClient::suggest_sticker_short_name(const std::string& title) {
    api::stickers_suggestShortName req;
    req.title = title;
    co_return co_await api().stickers().suggestShortName(req);
}

awaitable<std::shared_ptr<api::Imessages_StickerSet>> TelegramClient::change_sticker(
    const std::shared_ptr<api::IDocument>& sticker,
    const std::optional<std::string>& emoji,
    std::shared_ptr<api::IMaskCoords> mask_coords,
    const std::optional<std::string>& keywords) {
    api::stickers_changeSticker req;
    req.sticker = make_input_document(sticker, "change_sticker");
    req.emoji = emoji;
    if (mask_coords) req.mask_coords = std::move(mask_coords);
    req.keywords = keywords;
    co_return co_await api().stickers().changeSticker(req);
}

awaitable<std::shared_ptr<api::Imessages_StickerSet>> TelegramClient::rename_sticker_set(
    const std::string& short_name, const std::string& title) {
    api::stickers_renameStickerSet req;
    req.stickerset = make_input_sticker_set(short_name);
    req.title = title;
    co_return co_await api().stickers().renameStickerSet(req);
}

awaitable<bool> TelegramClient::delete_sticker_set(const std::string& short_name) {
    api::stickers_deleteStickerSet req;
    req.stickerset = make_input_sticker_set(short_name);
    co_return co_await api().stickers().deleteStickerSet(req);
}

awaitable<std::shared_ptr<api::Imessages_StickerSet>> TelegramClient::replace_sticker(
    const std::shared_ptr<api::IDocument>& sticker,
    const std::shared_ptr<api::IInputStickerSetItem>& new_sticker) {
    api::stickers_replaceSticker req;
    req.sticker = make_input_document(sticker, "replace_sticker");
    req.new_sticker = new_sticker;
    co_return co_await api().stickers().replaceSticker(req);
}

awaitable<std::shared_ptr<api::Istats_BroadcastStats>> TelegramClient::get_broadcast_stats(
    const std::string& channel_peer, bool dark) {
    api::stats_getBroadcastStats req;
    req.dark = dark;
    req.channel = co_await resolve_input_channel_async(channel_peer, "get_broadcast_stats");
    co_return co_await api().stats().getBroadcastStats(req);
}

awaitable<std::shared_ptr<api::IStatsGraph>> TelegramClient::load_async_stats_graph(
    const std::string& token, std::optional<int64_t> x) {
    api::stats_loadAsyncGraph req;
    req.token = token;
    req.x = x;
    co_return co_await api().stats().loadAsyncGraph(req);
}

awaitable<std::shared_ptr<api::Istats_MegagroupStats>> TelegramClient::get_megagroup_stats(
    const std::string& channel_peer, bool dark) {
    api::stats_getMegagroupStats req;
    req.dark = dark;
    req.channel = co_await resolve_input_channel_async(channel_peer, "get_megagroup_stats");
    co_return co_await api().stats().getMegagroupStats(req);
}

awaitable<std::shared_ptr<api::Istats_MessageStats>> TelegramClient::get_message_stats(
    const std::string& channel_peer, int32_t msg_id, bool dark) {
    api::stats_getMessageStats req;
    req.dark = dark;
    req.channel = co_await resolve_input_channel_async(channel_peer, "get_message_stats");
    req.msg_id = msg_id;
    co_return co_await api().stats().getMessageStats(req);
}

awaitable<std::shared_ptr<api::Istats_PublicForwards>> TelegramClient::get_message_public_forwards(
    const std::string& channel_peer, int32_t msg_id, const std::string& offset, int32_t limit) {
    api::stats_getMessagePublicForwards req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "get_message_public_forwards");
    req.msg_id = msg_id;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().stats().getMessagePublicForwards(req);
}

awaitable<std::shared_ptr<api::Istats_StoryStats>> TelegramClient::get_story_stats(
    const std::string& peer, int32_t story_id, bool dark) {
    api::stats_getStoryStats req;
    req.dark = dark;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_id;
    co_return co_await api().stats().getStoryStats(req);
}

awaitable<std::shared_ptr<api::Istats_PublicForwards>> TelegramClient::get_story_public_forwards(
    const std::string& peer, int32_t story_id, const std::string& offset, int32_t limit) {
    api::stats_getStoryPublicForwards req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_id;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().stats().getStoryPublicForwards(req);
}

awaitable<std::shared_ptr<api::Istats_PollStats>> TelegramClient::get_poll_stats(
    const std::string& peer, int32_t msg_id, bool dark) {
    api::stats_getPollStats req;
    req.dark = dark;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    co_return co_await api().stats().getPollStats(req);
}

awaitable<std::shared_ptr<api::Ipremium_BoostsList>> TelegramClient::get_boosts_list(
    const std::string& peer, bool gifts, const std::string& offset, int32_t limit) {
    api::premium_getBoostsList req;
    req.gifts = gifts;
    req.peer = co_await resolve_peer_async(peer);
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().premium().getBoostsList(req);
}

awaitable<std::shared_ptr<api::Ipremium_BoostsList>> TelegramClient::get_user_boosts(
    const std::string& peer, const std::string& user_peer) {
    api::premium_getUserBoosts req;
    req.peer = co_await resolve_peer_async(peer);
    req.user_id = co_await resolve_input_user_async(user_peer, "get_user_boosts");
    co_return co_await api().premium().getUserBoosts(req);
}

awaitable<std::shared_ptr<api::Iwallet_SecretPhraseParts>>
TelegramClient::export_wallet_secret_phrase(const std::string& password) {
    api::wallet_exportSecretPhrase req;
    if (!password.empty()) {
        req.password = co_await build_srp_password_async(password);
    }
    co_return co_await api().wallet().exportSecretPhrase(req);
}

awaitable<std::shared_ptr<api::Iwallet_EncryptedSecretPhrasePart>>
TelegramClient::fetch_wallet_encrypted_secret_phrase_part(
    const std::string& token, const std::vector<uint8_t>& public_key) {
    api::wallet_fetchEncryptedSecretPhrasePart req;
    req.token = token;
    req.public_key = public_key;
    co_return co_await api().wallet().fetchEncryptedSecretPhrasePart(req);
}

awaitable<std::shared_ptr<api::IWalletState>> TelegramClient::replace_wallet(
    const std::shared_ptr<api::IInputWalletReplacement>& wallet, const std::string& password) {
    api::wallet_replaceWallet req;
    req.wallet = wallet;
    if (!password.empty()) {
        req.password = co_await build_srp_password_async(password);
    }
    co_return co_await api().wallet().replaceWallet(req);
}

awaitable<std::shared_ptr<api::IWalletState>> TelegramClient::disable_wallet_backup(
    const std::string& password,
    const std::optional<std::vector<uint8_t>>& new_public_key,
    std::shared_ptr<api::IWalletOwnershipProof> proof) {
    api::wallet_disableBackup req;
    if (!password.empty()) {
        req.password = co_await build_srp_password_async(password);
    }
    req.new_public_key = new_public_key;
    if (proof) req.proof = std::move(proof);
    co_return co_await api().wallet().disableBackup(req);
}

awaitable<std::vector<std::shared_ptr<api::Iwallet_HolderDc>>>
TelegramClient::get_wallet_backup_holder_dcs() {
    api::wallet_getBackupHolderDcs req;
    co_return co_await api().wallet().getBackupHolderDcs(req);
}

awaitable<std::shared_ptr<api::IWalletState>> TelegramClient::enable_wallet_backup(
    const std::vector<std::vector<uint8_t>>& parts,
    const std::optional<std::vector<uint8_t>>& new_public_key,
    std::shared_ptr<api::IWalletOwnershipProof> proof) {
    api::wallet_enableBackup req;
    req.parts = parts;
    req.new_public_key = new_public_key;
    if (proof) req.proof = std::move(proof);
    co_return co_await api().wallet().enableBackup(req);
}

awaitable<std::shared_ptr<api::Iwallet_ProofChallenge>>
TelegramClient::get_wallet_proof_challenge() {
    api::wallet_getProofChallenge req;
    co_return co_await api().wallet().getProofChallenge(req);
}

awaitable<std::shared_ptr<api::Iwallet_TonConnectChallenge>>
TelegramClient::ton_connect_register_key(int64_t session_id, const std::string& client_id) {
    api::wallet_tonConnectRegisterKey req;
    req.session_id = session_id;
    req.client_id = client_id;
    co_return co_await api().wallet().tonConnectRegisterKey(req);
}

awaitable<bool> TelegramClient::ton_connect_submit_connect_result(
    int64_t session_id,
    const std::vector<uint8_t>& challenge_answer,
    const std::vector<uint8_t>& body,
    bool error,
    const std::optional<std::string>& trace_id) {
    api::wallet_tonConnectSubmitConnectResult req;
    req.error = error;
    req.session_id = session_id;
    req.challenge_answer = challenge_answer;
    req.body = body;
    req.trace_id = trace_id;
    co_return co_await api().wallet().tonConnectSubmitConnectResult(req);
}

awaitable<bool> TelegramClient::ton_connect_claim_request(
    int64_t session_id,
    int32_t msg_id,
    const std::string& app_request_id,
    bool declined,
    const std::optional<std::vector<uint8_t>>& challenge_answer) {
    api::wallet_tonConnectClaimRequest req;
    req.declined = declined;
    req.session_id = session_id;
    req.msg_id = msg_id;
    req.app_request_id = app_request_id;
    req.challenge_answer = challenge_answer;
    co_return co_await api().wallet().tonConnectClaimRequest(req);
}

awaitable<bool> TelegramClient::ton_connect_submit_response(
    int64_t session_id,
    int32_t msg_id,
    const std::vector<uint8_t>& body,
    const std::optional<std::string>& trace_id) {
    api::wallet_tonConnectSubmitResponse req;
    req.session_id = session_id;
    req.msg_id = msg_id;
    req.body = body;
    req.trace_id = trace_id;
    co_return co_await api().wallet().tonConnectSubmitResponse(req);
}

awaitable<std::shared_ptr<api::ITonConnectNextEventId>> TelegramClient::ton_connect_next_event_id(
    int64_t session_id) {
    api::wallet_tonConnectNextEventId req;
    req.session_id = session_id;
    co_return co_await api().wallet().tonConnectNextEventId(req);
}

awaitable<std::vector<std::shared_ptr<api::IInputChannel>>>
TelegramClient::resolve_input_channels_async(
    const std::vector<std::string>& peers, const char* caller) {
    std::vector<std::shared_ptr<api::IInputChannel>> out;
    out.reserve(peers.size());
    for (const auto& p : peers) {
        out.push_back(co_await resolve_input_channel_async(p, caller));
    }
    co_return out;
}

awaitable<bool> TelegramClient::report_channel_spam(
    const std::string& channel_peer,
    const std::string& participant_peer,
    const std::vector<int32_t>& msg_ids) {
    api::channels_reportSpam req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "report_channel_spam");
    req.participant = co_await resolve_peer_async(participant_peer);
    req.id = msg_ids;
    co_return co_await api().channels().reportSpam(req);
}

awaitable<std::shared_ptr<api::Ichannels_ChannelParticipant>>
TelegramClient::get_channel_participant(
    const std::string& channel_peer, const std::string& participant_peer) {
    api::channels_getParticipant req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "get_channel_participant");
    req.participant = co_await resolve_peer_async(participant_peer);
    co_return co_await api().channels().getParticipant(req);
}

awaitable<std::shared_ptr<api::Imessages_Chats>> TelegramClient::get_channels(
    const std::vector<std::string>& channel_peers) {
    api::channels_getChannels req;
    req.id = co_await resolve_input_channels_async(channel_peers, "get_channels");
    co_return co_await api().channels().getChannels(req);
}

awaitable<bool> TelegramClient::check_channel_username(
    const std::string& channel_peer, const std::string& username) {
    api::channels_checkUsername req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "check_channel_username");
    req.username = username;
    co_return co_await api().channels().checkUsername(req);
}

awaitable<std::shared_ptr<api::IExportedMessageLink>> TelegramClient::export_channel_message_link(
    const std::string& channel_peer, int32_t msg_id, bool grouped, bool thread) {
    api::channels_exportMessageLink req;
    req.grouped = grouped;
    req.thread = thread;
    req.channel = co_await resolve_input_channel_async(channel_peer, "export_channel_message_link");
    req.id = msg_id;
    co_return co_await api().channels().exportMessageLink(req);
}

awaitable<std::shared_ptr<api::Imessages_Chats>> TelegramClient::get_admined_public_channels(
    bool by_location, bool check_limit, bool for_personal, bool for_community_peer) {
    api::channels_getAdminedPublicChannels req;
    req.by_location = by_location;
    req.check_limit = check_limit;
    req.for_personal = for_personal;
    req.for_community_peer = for_community_peer;
    co_return co_await api().channels().getAdminedPublicChannels(req);
}

awaitable<bool> TelegramClient::read_channel_message_contents(
    const std::string& channel_peer, const std::vector<int32_t>& msg_ids) {
    api::channels_readMessageContents req;
    req.channel = co_await resolve_input_channel_async(
        channel_peer, "read_channel_message_contents");
    req.id = msg_ids;
    co_return co_await api().channels().readMessageContents(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::delete_channel_history(
    const std::string& channel_peer, int32_t max_id, bool for_everyone) {
    api::channels_deleteHistory req;
    req.for_everyone = for_everyone;
    req.channel = co_await resolve_input_channel_async(channel_peer, "delete_channel_history");
    req.max_id = max_id;
    co_return co_await api().channels().deleteHistory(req);
}

awaitable<std::shared_ptr<api::Imessages_Chats>> TelegramClient::get_groups_for_discussion() {
    api::channels_getGroupsForDiscussion req;
    co_return co_await api().channels().getGroupsForDiscussion(req);
}

awaitable<bool> TelegramClient::edit_channel_location(
    const std::string& channel_peer,
    double lat,
    double lng,
    const std::string& address,
    std::optional<int32_t> accuracy_radius) {
    api::channels_editLocation req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "edit_channel_location");
    auto geo = std::make_shared<api::inputGeoPoint>();
    geo->lat = lat;
    geo->long_ = lng;
    geo->accuracy_radius = accuracy_radius;
    req.geo_point = std::move(geo);
    req.address = address;
    co_return co_await api().channels().editLocation(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::convert_to_gigagroup(
    const std::string& channel_peer) {
    api::channels_convertToGigagroup req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "convert_to_gigagroup");
    co_return co_await api().channels().convertToGigagroup(req);
}

awaitable<bool> TelegramClient::reorder_channel_usernames(
    const std::string& channel_peer, const std::vector<std::string>& order) {
    api::channels_reorderUsernames req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "reorder_channel_usernames");
    req.order = order;
    co_return co_await api().channels().reorderUsernames(req);
}

awaitable<bool> TelegramClient::toggle_channel_username(
    const std::string& channel_peer, const std::string& username, bool active) {
    api::channels_toggleUsername req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "toggle_channel_username");
    req.username = username;
    req.active = active;
    co_return co_await api().channels().toggleUsername(req);
}

awaitable<bool> TelegramClient::deactivate_all_channel_usernames(
    const std::string& channel_peer) {
    api::channels_deactivateAllUsernames req;
    req.channel = co_await resolve_input_channel_async(
        channel_peer, "deactivate_all_channel_usernames");
    co_return co_await api().channels().deactivateAllUsernames(req);
}

awaitable<bool> TelegramClient::report_anti_spam_false_positive(
    const std::string& channel_peer, int32_t msg_id) {
    api::channels_reportAntiSpamFalsePositive req;
    req.channel = co_await resolve_input_channel_async(
        channel_peer, "report_anti_spam_false_positive");
    req.msg_id = msg_id;
    co_return co_await api().channels().reportAntiSpamFalsePositive(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_channel_participants_hidden(
    const std::string& channel_peer, bool enabled) {
    api::channels_toggleParticipantsHidden req;
    req.channel = co_await resolve_input_channel_async(
        channel_peer, "toggle_channel_participants_hidden");
    req.enabled = enabled;
    co_return co_await api().channels().toggleParticipantsHidden(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::update_channel_color(
    const std::string& channel_peer,
    std::optional<int32_t> color,
    std::optional<int64_t> background_emoji_id,
    bool for_profile) {
    api::channels_updateColor req;
    req.for_profile = for_profile;
    req.channel = co_await resolve_input_channel_async(channel_peer, "update_channel_color");
    req.color = color;
    req.background_emoji_id = background_emoji_id;
    co_return co_await api().channels().updateColor(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_view_forum_as_messages(
    const std::string& channel_peer, bool enabled) {
    api::channels_toggleViewForumAsMessages req;
    req.channel = co_await resolve_input_channel_async(
        channel_peer, "toggle_view_forum_as_messages");
    req.enabled = enabled;
    co_return co_await api().channels().toggleViewForumAsMessages(req);
}

awaitable<std::shared_ptr<api::Imessages_Chats>> TelegramClient::get_channel_recommendations(
    const std::optional<std::string>& channel_peer) {
    api::channels_getChannelRecommendations req;
    if (channel_peer.has_value() && !channel_peer->empty()) {
        req.channel = co_await resolve_input_channel_async(
            *channel_peer, "get_channel_recommendations");
    }
    co_return co_await api().channels().getChannelRecommendations(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::update_channel_emoji_status(
    const std::string& channel_peer, std::shared_ptr<api::IEmojiStatus> emoji_status) {
    api::channels_updateEmojiStatus req;
    req.channel = co_await resolve_input_channel_async(
        channel_peer, "update_channel_emoji_status");
    req.emoji_status = std::move(emoji_status);
    co_return co_await api().channels().updateEmojiStatus(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_boosts_to_unblock_restrictions(
    const std::string& channel_peer, int32_t boosts) {
    api::channels_setBoostsToUnblockRestrictions req;
    req.channel = co_await resolve_input_channel_async(
        channel_peer, "set_boosts_to_unblock_restrictions");
    req.boosts = boosts;
    co_return co_await api().channels().setBoostsToUnblockRestrictions(req);
}

awaitable<bool> TelegramClient::set_channel_emoji_stickers(
    const std::string& channel_peer, const std::string& short_name) {
    api::channels_setEmojiStickers req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "set_channel_emoji_stickers");
    req.stickerset = make_input_sticker_set(short_name);
    co_return co_await api().channels().setEmojiStickers(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::restrict_sponsored_messages(
    const std::string& channel_peer, bool restricted) {
    api::channels_restrictSponsoredMessages req;
    req.channel = co_await resolve_input_channel_async(
        channel_peer, "restrict_sponsored_messages");
    req.restricted = restricted;
    co_return co_await api().channels().restrictSponsoredMessages(req);
}

awaitable<std::shared_ptr<api::Imessages_Messages>> TelegramClient::search_channel_posts(
    const std::optional<std::string>& hashtag,
    const std::optional<std::string>& query,
    int32_t offset_rate,
    const std::string& offset_peer,
    int32_t offset_id,
    int32_t limit,
    std::optional<int64_t> allow_paid_stars) {
    api::channels_searchPosts req;
    req.hashtag = hashtag;
    req.query = query;
    req.offset_rate = offset_rate;
    req.offset_peer = offset_peer.empty()
        ? std::static_pointer_cast<api::IInputPeer>(std::make_shared<api::inputPeerEmpty>())
        : co_await resolve_peer_async(offset_peer);
    req.offset_id = offset_id;
    req.limit = limit;
    req.allow_paid_stars = allow_paid_stars;
    co_return co_await api().channels().searchPosts(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::update_channel_paid_messages_price(
    const std::string& channel_peer,
    int64_t send_paid_messages_stars,
    bool broadcast_messages_allowed) {
    api::channels_updatePaidMessagesPrice req;
    req.broadcast_messages_allowed = broadcast_messages_allowed;
    req.channel = co_await resolve_input_channel_async(
        channel_peer, "update_channel_paid_messages_price");
    req.send_paid_messages_stars = send_paid_messages_stars;
    co_return co_await api().channels().updatePaidMessagesPrice(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_channel_autotranslation(
    const std::string& channel_peer, bool enabled) {
    api::channels_toggleAutotranslation req;
    req.channel = co_await resolve_input_channel_async(
        channel_peer, "toggle_channel_autotranslation");
    req.enabled = enabled;
    co_return co_await api().channels().toggleAutotranslation(req);
}

awaitable<std::shared_ptr<api::IUser>> TelegramClient::get_channel_message_author(
    const std::string& channel_peer, int32_t msg_id) {
    api::channels_getMessageAuthor req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "get_channel_message_author");
    req.id = msg_id;
    co_return co_await api().channels().getMessageAuthor(req);
}

awaitable<std::shared_ptr<api::ISearchPostsFlood>> TelegramClient::check_search_posts_flood(
    const std::optional<std::string>& query) {
    api::channels_checkSearchPostsFlood req;
    req.query = query;
    co_return co_await api().channels().checkSearchPostsFlood(req);
}

awaitable<bool> TelegramClient::set_channel_main_profile_tab(
    const std::string& channel_peer, std::shared_ptr<api::IProfileTab> tab) {
    api::channels_setMainProfileTab req;
    req.channel = co_await resolve_input_channel_async(
        channel_peer, "set_channel_main_profile_tab");
    req.tab = std::move(tab);
    co_return co_await api().channels().setMainProfileTab(req);
}

awaitable<std::shared_ptr<api::IDataJSON>> TelegramClient::send_bot_custom_request(
    const std::string& custom_method, const std::string& params_json) {
    api::bots_sendCustomRequest req;
    req.custom_method = custom_method;
    req.params = make_data_json(params_json);
    co_return co_await api().bots().sendCustomRequest(req);
}

awaitable<bool> TelegramClient::answer_bot_webhook_json_query(
    int64_t query_id, const std::string& data_json) {
    api::bots_answerWebhookJSONQuery req;
    req.query_id = query_id;
    req.data = make_data_json(data_json);
    co_return co_await api().bots().answerWebhookJSONQuery(req);
}

awaitable<std::shared_ptr<api::IBotMenuButton>> TelegramClient::get_bot_menu_button(
    const std::string& user_peer) {
    api::bots_getBotMenuButton req;
    req.user_id = co_await resolve_input_user_async(user_peer, "get_bot_menu_button");
    co_return co_await api().bots().getBotMenuButton(req);
}

awaitable<bool> TelegramClient::set_bot_broadcast_default_admin_rights(
    const ChatAdminRights& rights) {
    api::bots_setBotBroadcastDefaultAdminRights req;
    req.admin_rights = make_chat_admin_rights(rights);
    co_return co_await api().bots().setBotBroadcastDefaultAdminRights(req);
}

awaitable<bool> TelegramClient::set_bot_group_default_admin_rights(
    const ChatAdminRights& rights) {
    api::bots_setBotGroupDefaultAdminRights req;
    req.admin_rights = make_chat_admin_rights(rights);
    co_return co_await api().bots().setBotGroupDefaultAdminRights(req);
}

awaitable<bool> TelegramClient::reorder_bot_usernames(
    const std::string& bot_peer, const std::vector<std::string>& order) {
    api::bots_reorderUsernames req;
    req.bot = co_await resolve_input_user_async(bot_peer, "reorder_bot_usernames");
    req.order = order;
    co_return co_await api().bots().reorderUsernames(req);
}

awaitable<bool> TelegramClient::toggle_bot_username(
    const std::string& bot_peer, const std::string& username, bool active) {
    api::bots_toggleUsername req;
    req.bot = co_await resolve_input_user_async(bot_peer, "toggle_bot_username");
    req.username = username;
    req.active = active;
    co_return co_await api().bots().toggleUsername(req);
}

awaitable<bool> TelegramClient::can_bot_send_message(const std::string& bot_peer) {
    api::bots_canSendMessage req;
    req.bot = co_await resolve_input_user_async(bot_peer, "can_bot_send_message");
    co_return co_await api().bots().canSendMessage(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::allow_bot_send_message(
    const std::string& bot_peer) {
    api::bots_allowSendMessage req;
    req.bot = co_await resolve_input_user_async(bot_peer, "allow_bot_send_message");
    co_return co_await api().bots().allowSendMessage(req);
}

awaitable<std::shared_ptr<api::IDataJSON>> TelegramClient::invoke_webview_custom_method(
    const std::string& bot_peer,
    const std::string& custom_method,
    const std::string& params_json) {
    api::bots_invokeWebViewCustomMethod req;
    req.bot = co_await resolve_input_user_async(bot_peer, "invoke_webview_custom_method");
    req.custom_method = custom_method;
    req.params = make_data_json(params_json);
    co_return co_await api().bots().invokeWebViewCustomMethod(req);
}

awaitable<std::shared_ptr<api::Ibots_PopularAppBots>> TelegramClient::get_popular_app_bots(
    const std::string& offset, int32_t limit) {
    api::bots_getPopularAppBots req;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().bots().getPopularAppBots(req);
}

awaitable<std::shared_ptr<api::IBotPreviewMedia>> TelegramClient::add_bot_preview_media(
    const std::string& bot_peer,
    const std::string& lang_code,
    std::shared_ptr<api::IInputMedia> media) {
    api::bots_addPreviewMedia req;
    req.bot = co_await resolve_input_user_async(bot_peer, "add_bot_preview_media");
    req.lang_code = lang_code;
    req.media = std::move(media);
    co_return co_await api().bots().addPreviewMedia(req);
}

awaitable<std::shared_ptr<api::IBotPreviewMedia>> TelegramClient::edit_bot_preview_media(
    const std::string& bot_peer,
    const std::string& lang_code,
    std::shared_ptr<api::IInputMedia> media,
    std::shared_ptr<api::IInputMedia> new_media) {
    api::bots_editPreviewMedia req;
    req.bot = co_await resolve_input_user_async(bot_peer, "edit_bot_preview_media");
    req.lang_code = lang_code;
    req.media = std::move(media);
    req.new_media = std::move(new_media);
    co_return co_await api().bots().editPreviewMedia(req);
}

awaitable<bool> TelegramClient::delete_bot_preview_media(
    const std::string& bot_peer,
    const std::string& lang_code,
    const std::vector<std::shared_ptr<api::IInputMedia>>& media) {
    api::bots_deletePreviewMedia req;
    req.bot = co_await resolve_input_user_async(bot_peer, "delete_bot_preview_media");
    req.lang_code = lang_code;
    req.media = media;
    co_return co_await api().bots().deletePreviewMedia(req);
}

awaitable<bool> TelegramClient::reorder_bot_preview_medias(
    const std::string& bot_peer,
    const std::string& lang_code,
    const std::vector<std::shared_ptr<api::IInputMedia>>& order) {
    api::bots_reorderPreviewMedias req;
    req.bot = co_await resolve_input_user_async(bot_peer, "reorder_bot_preview_medias");
    req.lang_code = lang_code;
    req.order = order;
    co_return co_await api().bots().reorderPreviewMedias(req);
}

awaitable<std::shared_ptr<api::Ibots_PreviewInfo>> TelegramClient::get_bot_preview_info(
    const std::string& bot_peer, const std::string& lang_code) {
    api::bots_getPreviewInfo req;
    req.bot = co_await resolve_input_user_async(bot_peer, "get_bot_preview_info");
    req.lang_code = lang_code;
    co_return co_await api().bots().getPreviewInfo(req);
}

awaitable<std::vector<std::shared_ptr<api::IBotPreviewMedia>>>
TelegramClient::get_bot_preview_medias(const std::string& bot_peer) {
    api::bots_getPreviewMedias req;
    req.bot = co_await resolve_input_user_async(bot_peer, "get_bot_preview_medias");
    co_return co_await api().bots().getPreviewMedias(req);
}

awaitable<bool> TelegramClient::update_user_emoji_status_from_bot(
    const std::string& user_peer, std::shared_ptr<api::IEmojiStatus> emoji_status) {
    api::bots_updateUserEmojiStatus req;
    req.user_id = co_await resolve_input_user_async(user_peer, "update_user_emoji_status_from_bot");
    req.emoji_status = std::move(emoji_status);
    co_return co_await api().bots().updateUserEmojiStatus(req);
}

awaitable<bool> TelegramClient::toggle_user_emoji_status_permission(
    const std::string& bot_peer, bool enabled) {
    api::bots_toggleUserEmojiStatusPermission req;
    req.bot = co_await resolve_input_user_async(bot_peer, "toggle_user_emoji_status_permission");
    req.enabled = enabled;
    co_return co_await api().bots().toggleUserEmojiStatusPermission(req);
}

awaitable<bool> TelegramClient::check_bot_download_file_params(
    const std::string& bot_peer, const std::string& file_name, const std::string& url) {
    api::bots_checkDownloadFileParams req;
    req.bot = co_await resolve_input_user_async(bot_peer, "check_bot_download_file_params");
    req.file_name = file_name;
    req.url = url;
    co_return co_await api().bots().checkDownloadFileParams(req);
}

awaitable<std::vector<std::shared_ptr<api::IUser>>> TelegramClient::get_admined_bots() {
    api::bots_getAdminedBots req;
    co_return co_await api().bots().getAdminedBots(req);
}

awaitable<std::shared_ptr<api::IStarRefProgram>> TelegramClient::update_bot_star_ref_program(
    const std::string& bot_peer,
    int32_t commission_permille,
    std::optional<int32_t> duration_months) {
    api::bots_updateStarRefProgram req;
    req.bot = co_await resolve_input_user_async(bot_peer, "update_bot_star_ref_program");
    req.commission_permille = commission_permille;
    req.duration_months = duration_months;
    co_return co_await api().bots().updateStarRefProgram(req);
}

awaitable<std::shared_ptr<api::Iusers_Users>> TelegramClient::get_bot_recommendations(
    const std::string& bot_peer) {
    api::bots_getBotRecommendations req;
    req.bot = co_await resolve_input_user_async(bot_peer, "get_bot_recommendations");
    co_return co_await api().bots().getBotRecommendations(req);
}

awaitable<bool> TelegramClient::check_bot_username(const std::string& username, bool additional) {
    api::bots_checkUsername req;
    req.additional = additional;
    req.username = username;
    co_return co_await api().bots().checkUsername(req);
}

awaitable<std::shared_ptr<api::IUser>> TelegramClient::create_bot(
    const std::string& name,
    const std::string& username,
    const std::string& manager_peer,
    bool via_deeplink) {
    api::bots_createBot req;
    req.via_deeplink = via_deeplink;
    req.name = name;
    req.username = username;
    req.manager_id = co_await resolve_input_user_async(manager_peer, "create_bot");
    co_return co_await api().bots().createBot(req);
}

awaitable<std::shared_ptr<api::Ibots_ExportedBotToken>> TelegramClient::export_bot_token(
    const std::string& bot_peer, bool revoke) {
    api::bots_exportBotToken req;
    req.bot = co_await resolve_input_user_async(bot_peer, "export_bot_token");
    req.revoke = revoke;
    co_return co_await api().bots().exportBotToken(req);
}

awaitable<std::shared_ptr<api::Ibots_RequestedButton>> TelegramClient::request_webview_button(
    const std::string& user_peer, std::shared_ptr<api::IKeyboardButton> button) {
    api::bots_requestWebViewButton req;
    req.user_id = co_await resolve_input_user_async(user_peer, "request_webview_button");
    req.button = std::move(button);
    co_return co_await api().bots().requestWebViewButton(req);
}

awaitable<std::shared_ptr<api::IKeyboardButton>> TelegramClient::get_requested_webview_button(
    const std::string& bot_peer, const std::string& webapp_req_id) {
    api::bots_getRequestedWebViewButton req;
    req.bot = co_await resolve_input_user_async(bot_peer, "get_requested_webview_button");
    req.webapp_req_id = webapp_req_id;
    co_return co_await api().bots().getRequestedWebViewButton(req);
}

awaitable<std::shared_ptr<api::Ibots_AccessSettings>> TelegramClient::get_bot_access_settings(
    const std::string& bot_peer) {
    api::bots_getAccessSettings req;
    req.bot = co_await resolve_input_user_async(bot_peer, "get_bot_access_settings");
    co_return co_await api().bots().getAccessSettings(req);
}

awaitable<bool> TelegramClient::edit_bot_access_settings(
    const std::string& bot_peer,
    bool restricted,
    const std::optional<std::vector<std::string>>& add_users) {
    api::bots_editAccessSettings req;
    req.restricted = restricted;
    req.bot = co_await resolve_input_user_async(bot_peer, "edit_bot_access_settings");
    if (add_users.has_value()) {
        req.add_users = co_await resolve_input_users_async(*add_users, "edit_bot_access_settings");
    }
    co_return co_await api().bots().editAccessSettings(req);
}

awaitable<bool> TelegramClient::set_join_chat_bot_results(
    int64_t query_id, std::shared_ptr<api::IJoinChatBotResult> result) {
    api::bots_setJoinChatResults req;
    req.query_id = query_id;
    req.result = std::move(result);
    co_return co_await api().bots().setJoinChatResults(req);
}

awaitable<std::vector<int32_t>> TelegramClient::get_contact_ids(int64_t hash) {
    api::contacts_getContactIDs req;
    req.hash = hash;
    co_return co_await api().contacts().getContactIDs(req);
}

awaitable<bool> TelegramClient::delete_contacts_by_phones(
    const std::vector<std::string>& phones) {
    api::contacts_deleteByPhones req;
    req.phones = phones;
    co_return co_await api().contacts().deleteByPhones(req);
}

awaitable<std::shared_ptr<api::Icontacts_TopPeers>> TelegramClient::get_top_peers(
    bool correspondents,
    bool bots_pm,
    bool bots_inline,
    bool phone_calls,
    bool forward_users,
    bool forward_chats,
    bool groups,
    bool channels,
    bool bots_app,
    bool bots_guestchat,
    int32_t offset,
    int32_t limit,
    int64_t hash) {
    api::contacts_getTopPeers req;
    req.correspondents = correspondents;
    req.bots_pm = bots_pm;
    req.bots_inline = bots_inline;
    req.phone_calls = phone_calls;
    req.forward_users = forward_users;
    req.forward_chats = forward_chats;
    req.groups = groups;
    req.channels = channels;
    req.bots_app = bots_app;
    req.bots_guestchat = bots_guestchat;
    req.offset = offset;
    req.limit = limit;
    req.hash = hash;
    co_return co_await api().contacts().getTopPeers(req);
}

awaitable<bool> TelegramClient::reset_top_peer_rating(
    std::shared_ptr<api::ITopPeerCategory> category, const std::string& peer) {
    api::contacts_resetTopPeerRating req;
    req.category = std::move(category);
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().contacts().resetTopPeerRating(req);
}

awaitable<bool> TelegramClient::reset_saved_contacts() {
    api::contacts_resetSaved req;
    co_return co_await api().contacts().resetSaved(req);
}

awaitable<std::vector<std::shared_ptr<api::ISavedContact>>> TelegramClient::get_saved_contacts() {
    api::contacts_getSaved req;
    co_return co_await api().contacts().getSaved(req);
}

awaitable<bool> TelegramClient::toggle_top_peers(bool enabled) {
    api::contacts_toggleTopPeers req;
    req.enabled = enabled;
    co_return co_await api().contacts().toggleTopPeers(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::add_user_contact(
    const std::string& user_peer,
    const std::string& first_name,
    const std::string& last_name,
    const std::string& phone,
    bool add_phone_privacy_exception,
    const std::string& note_html) {
    api::contacts_addContact req;
    req.add_phone_privacy_exception = add_phone_privacy_exception;
    req.id = co_await resolve_input_user_async(user_peer, "add_user_contact");
    req.first_name = first_name;
    req.last_name = last_name;
    req.phone = phone;
    if (!note_html.empty()) {
        req.note = make_text_with_entities_from_html(note_html);
    }
    co_return co_await api().contacts().addContact(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::accept_contact(
    const std::string& user_peer) {
    api::contacts_acceptContact req;
    req.id = co_await resolve_input_user_async(user_peer, "accept_contact");
    co_return co_await api().contacts().acceptContact(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_located_contacts(
    double lat,
    double lng,
    std::optional<int32_t> accuracy_radius,
    std::optional<int32_t> self_expires,
    bool background) {
    api::contacts_getLocated req;
    req.background = background;
    auto geo = std::make_shared<api::inputGeoPoint>();
    geo->lat = lat;
    geo->long_ = lng;
    geo->accuracy_radius = accuracy_radius;
    req.geo_point = std::move(geo);
    req.self_expires = self_expires;
    co_return co_await api().contacts().getLocated(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::block_from_replies(
    int32_t msg_id, bool delete_message, bool delete_history, bool report_spam) {
    api::contacts_blockFromReplies req;
    req.delete_message = delete_message;
    req.delete_history = delete_history;
    req.report_spam = report_spam;
    req.msg_id = msg_id;
    co_return co_await api().contacts().blockFromReplies(req);
}

awaitable<std::shared_ptr<api::Icontacts_ResolvedPeer>> TelegramClient::resolve_phone(
    const std::string& phone) {
    api::contacts_resolvePhone req;
    req.phone = phone;
    co_return co_await api().contacts().resolvePhone(req);
}

awaitable<std::shared_ptr<api::IExportedContactToken>> TelegramClient::export_contact_token() {
    api::contacts_exportContactToken req;
    co_return co_await api().contacts().exportContactToken(req);
}

awaitable<std::shared_ptr<api::IUser>> TelegramClient::import_contact_token(
    const std::string& token) {
    api::contacts_importContactToken req;
    req.token = token;
    co_return co_await api().contacts().importContactToken(req);
}

awaitable<bool> TelegramClient::edit_close_friends(const std::vector<int64_t>& user_ids) {
    api::contacts_editCloseFriends req;
    req.id = user_ids;
    co_return co_await api().contacts().editCloseFriends(req);
}

awaitable<bool> TelegramClient::set_blocked_peers(
    const std::vector<std::string>& peers, int32_t limit, bool my_stories_from) {
    api::contacts_setBlocked req;
    req.my_stories_from = my_stories_from;
    req.id = co_await resolve_peers_async(peers);
    req.limit = limit;
    co_return co_await api().contacts().setBlocked(req);
}

awaitable<std::shared_ptr<api::Icontacts_ContactBirthdays>>
TelegramClient::get_contact_birthdays() {
    api::contacts_getBirthdays req;
    co_return co_await api().contacts().getBirthdays(req);
}

awaitable<std::shared_ptr<api::Icontacts_SponsoredPeers>> TelegramClient::get_sponsored_peers(
    const std::string& query) {
    api::contacts_getSponsoredPeers req;
    req.q = query;
    co_return co_await api().contacts().getSponsoredPeers(req);
}

awaitable<bool> TelegramClient::update_contact_note(
    const std::string& user_peer, const std::string& note_html) {
    api::contacts_updateContactNote req;
    req.id = co_await resolve_input_user_async(user_peer, "update_contact_note");
    req.note = make_text_with_entities_from_html(note_html);
    co_return co_await api().contacts().updateContactNote(req);
}

awaitable<std::shared_ptr<api::Istories_CanSendStoryCount>> TelegramClient::can_send_story(
    const std::string& peer) {
    api::stories_canSendStory req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().stories().canSendStory(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_story(
    const std::string& peer,
    int32_t story_id,
    std::shared_ptr<api::IInputMedia> media,
    const std::optional<std::string>& caption,
    const MessageSendOptions& opts,
    const std::optional<std::vector<std::shared_ptr<api::IMediaArea>>>& media_areas,
    const std::optional<std::vector<std::shared_ptr<api::IInputPrivacyRule>>>& privacy_rules,
    const std::shared_ptr<api::IDocument>& music) {
    api::stories_editStory req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_id;
    if (media) req.media = std::move(media);
    req.media_areas = media_areas;
    if (caption.has_value()) {
        populate_text_and_entities(*caption, opts, req.caption, req.entities);
    }
    req.privacy_rules = privacy_rules;
    if (music) req.music = make_input_document(music, "edit_story");
    co_return co_await api().stories().editStory(req);
}

awaitable<std::vector<int32_t>> TelegramClient::toggle_stories_pinned(
    const std::string& peer, const std::vector<int32_t>& story_ids, bool pinned) {
    api::stories_togglePinned req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_ids;
    req.pinned = pinned;
    co_return co_await api().stories().togglePinned(req);
}

awaitable<std::shared_ptr<api::Istories_AllStories>> TelegramClient::get_all_stories(
    bool next, bool hidden, const std::optional<std::string>& state) {
    api::stories_getAllStories req;
    req.next = next;
    req.hidden = hidden;
    req.state = state;
    co_return co_await api().stories().getAllStories(req);
}

awaitable<std::shared_ptr<api::Istories_Stories>> TelegramClient::get_pinned_stories(
    const std::string& peer, int32_t offset_id, int32_t limit) {
    api::stories_getPinnedStories req;
    req.peer = co_await resolve_peer_async(peer);
    req.offset_id = offset_id;
    req.limit = limit;
    co_return co_await api().stories().getPinnedStories(req);
}

awaitable<std::shared_ptr<api::Istories_Stories>> TelegramClient::get_stories_archive(
    const std::string& peer, int32_t offset_id, int32_t limit) {
    api::stories_getStoriesArchive req;
    req.peer = co_await resolve_peer_async(peer);
    req.offset_id = offset_id;
    req.limit = limit;
    co_return co_await api().stories().getStoriesArchive(req);
}

awaitable<std::shared_ptr<api::Istories_Stories>> TelegramClient::get_stories_by_id(
    const std::string& peer, const std::vector<int32_t>& story_ids) {
    api::stories_getStoriesByID req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_ids;
    co_return co_await api().stories().getStoriesByID(req);
}

awaitable<bool> TelegramClient::toggle_all_stories_hidden(bool hidden) {
    api::stories_toggleAllStoriesHidden req;
    req.hidden = hidden;
    co_return co_await api().stories().toggleAllStoriesHidden(req);
}

awaitable<bool> TelegramClient::increment_story_views(
    const std::string& peer, const std::vector<int32_t>& story_ids) {
    api::stories_incrementStoryViews req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_ids;
    co_return co_await api().stories().incrementStoryViews(req);
}

awaitable<std::shared_ptr<api::Istories_StoryViewsList>> TelegramClient::get_story_views_list(
    const std::string& peer,
    int32_t story_id,
    const std::string& offset,
    int32_t limit,
    const std::optional<std::string>& query,
    bool just_contacts,
    bool reactions_first,
    bool forwards_first) {
    api::stories_getStoryViewsList req;
    req.just_contacts = just_contacts;
    req.reactions_first = reactions_first;
    req.forwards_first = forwards_first;
    req.peer = co_await resolve_peer_async(peer);
    req.q = query;
    req.id = story_id;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().stories().getStoryViewsList(req);
}

awaitable<std::shared_ptr<api::Istories_StoryViews>> TelegramClient::get_stories_views(
    const std::string& peer, const std::vector<int32_t>& story_ids) {
    api::stories_getStoriesViews req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_ids;
    co_return co_await api().stories().getStoriesViews(req);
}

awaitable<std::shared_ptr<api::IExportedStoryLink>> TelegramClient::export_story_link(
    const std::string& peer, int32_t story_id) {
    api::stories_exportStoryLink req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_id;
    co_return co_await api().stories().exportStoryLink(req);
}

awaitable<std::shared_ptr<api::IReportResult>> TelegramClient::report_stories(
    const std::string& peer,
    const std::vector<int32_t>& story_ids,
    const std::vector<uint8_t>& option,
    const std::string& message) {
    api::stories_report req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_ids;
    req.option = option;
    req.message = message;
    co_return co_await api().stories().report(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::activate_stories_stealth_mode(
    bool past, bool future) {
    api::stories_activateStealthMode req;
    req.past = past;
    req.future = future;
    co_return co_await api().stories().activateStealthMode(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_all_read_peer_stories() {
    api::stories_getAllReadPeerStories req;
    co_return co_await api().stories().getAllReadPeerStories(req);
}

awaitable<std::vector<std::shared_ptr<api::IRecentStory>>>
TelegramClient::get_peer_stories_max_ids(const std::vector<std::string>& peers) {
    api::stories_getPeerMaxIDs req;
    req.id = co_await resolve_peers_async(peers);
    co_return co_await api().stories().getPeerMaxIDs(req);
}

awaitable<std::shared_ptr<api::Imessages_Chats>> TelegramClient::get_chats_to_send_stories() {
    api::stories_getChatsToSend req;
    co_return co_await api().stories().getChatsToSend(req);
}

awaitable<bool> TelegramClient::toggle_peer_stories_hidden(
    const std::string& peer, bool hidden) {
    api::stories_togglePeerStoriesHidden req;
    req.peer = co_await resolve_peer_async(peer);
    req.hidden = hidden;
    co_return co_await api().stories().togglePeerStoriesHidden(req);
}

awaitable<std::shared_ptr<api::Istories_StoryReactionsList>>
TelegramClient::get_story_reactions_list(
    const std::string& peer,
    int32_t story_id,
    std::shared_ptr<api::IReaction> reaction,
    const std::optional<std::string>& offset,
    int32_t limit,
    bool forwards_first) {
    api::stories_getStoryReactionsList req;
    req.forwards_first = forwards_first;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_id;
    if (reaction) req.reaction = std::move(reaction);
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().stories().getStoryReactionsList(req);
}

awaitable<bool> TelegramClient::toggle_stories_pinned_to_top(
    const std::string& peer, const std::vector<int32_t>& story_ids) {
    api::stories_togglePinnedToTop req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = story_ids;
    co_return co_await api().stories().togglePinnedToTop(req);
}

awaitable<std::shared_ptr<api::Istories_FoundStories>> TelegramClient::search_story_posts(
    const std::optional<std::string>& hashtag,
    std::shared_ptr<api::IMediaArea> area,
    const std::optional<std::string>& peer,
    const std::string& offset,
    int32_t limit) {
    api::stories_searchPosts req;
    req.hashtag = hashtag;
    if (area) req.area = std::move(area);
    if (peer.has_value() && !peer->empty()) {
        req.peer = co_await resolve_peer_async(*peer);
    }
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().stories().searchPosts(req);
}

awaitable<std::shared_ptr<api::IStoryAlbum>> TelegramClient::create_story_album(
    const std::string& peer, const std::string& title, const std::vector<int32_t>& stories) {
    api::stories_createAlbum req;
    req.peer = co_await resolve_peer_async(peer);
    req.title = title;
    req.stories = stories;
    co_return co_await api().stories().createAlbum(req);
}

awaitable<std::shared_ptr<api::IStoryAlbum>> TelegramClient::update_story_album(
    const std::string& peer,
    int32_t album_id,
    const std::optional<std::string>& title,
    const std::optional<std::vector<int32_t>>& delete_stories,
    const std::optional<std::vector<int32_t>>& add_stories,
    const std::optional<std::vector<int32_t>>& order) {
    api::stories_updateAlbum req;
    req.peer = co_await resolve_peer_async(peer);
    req.album_id = album_id;
    req.title = title;
    req.delete_stories = delete_stories;
    req.add_stories = add_stories;
    req.order = order;
    co_return co_await api().stories().updateAlbum(req);
}

awaitable<bool> TelegramClient::reorder_story_albums(
    const std::string& peer, const std::vector<int32_t>& order) {
    api::stories_reorderAlbums req;
    req.peer = co_await resolve_peer_async(peer);
    req.order = order;
    co_return co_await api().stories().reorderAlbums(req);
}

awaitable<bool> TelegramClient::delete_story_album(
    const std::string& peer, int32_t album_id) {
    api::stories_deleteAlbum req;
    req.peer = co_await resolve_peer_async(peer);
    req.album_id = album_id;
    co_return co_await api().stories().deleteAlbum(req);
}

awaitable<std::shared_ptr<api::Istories_Albums>> TelegramClient::get_story_albums(
    const std::string& peer, int64_t hash) {
    api::stories_getAlbums req;
    req.peer = co_await resolve_peer_async(peer);
    req.hash = hash;
    co_return co_await api().stories().getAlbums(req);
}

awaitable<std::shared_ptr<api::Istories_Stories>> TelegramClient::get_story_album_stories(
    const std::string& peer, int32_t album_id, int32_t offset, int32_t limit) {
    api::stories_getAlbumStories req;
    req.peer = co_await resolve_peer_async(peer);
    req.album_id = album_id;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().stories().getAlbumStories(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::start_live_story(
    const std::string& peer,
    const std::optional<std::string>& caption,
    const MessageSendOptions& opts,
    std::vector<std::shared_ptr<api::IInputPrivacyRule>> privacy_rules,
    bool pinned,
    bool noforwards,
    bool rtmp_stream,
    std::optional<bool> messages_enabled,
    std::optional<int64_t> send_paid_messages_stars) {
    api::stories_startLive req;
    req.pinned = pinned;
    req.noforwards = noforwards;
    req.rtmp_stream = rtmp_stream;
    req.peer = co_await resolve_peer_async(peer);
    if (caption.has_value()) {
        populate_text_and_entities(*caption, opts, req.caption, req.entities);
    }
    if (privacy_rules.empty()) {
        privacy_rules.push_back(std::make_shared<api::inputPrivacyValueAllowAll>());
    }
    req.privacy_rules = std::move(privacy_rules);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.messages_enabled = messages_enabled;
    req.send_paid_messages_stars = send_paid_messages_stars;
    co_return co_await api().stories().startLive(req);
}

awaitable<std::shared_ptr<api::INearestDc>> TelegramClient::get_nearest_dc() {
    api::help_getNearestDc req;
    co_return co_await api().help().getNearestDc(req);
}

awaitable<std::shared_ptr<api::Ihelp_AppUpdate>> TelegramClient::get_app_update(
    const std::string& source) {
    api::help_getAppUpdate req;
    req.source = source;
    co_return co_await api().help().getAppUpdate(req);
}

awaitable<std::shared_ptr<api::Ihelp_InviteText>> TelegramClient::get_invite_text() {
    api::help_getInviteText req;
    co_return co_await api().help().getInviteText(req);
}

awaitable<std::shared_ptr<api::Ihelp_Support>> TelegramClient::get_support() {
    api::help_getSupport req;
    co_return co_await api().help().getSupport(req);
}

awaitable<bool> TelegramClient::set_bot_updates_status(
    int32_t pending_updates_count, const std::string& message) {
    api::help_setBotUpdatesStatus req;
    req.pending_updates_count = pending_updates_count;
    req.message = message;
    co_return co_await api().help().setBotUpdatesStatus(req);
}

awaitable<std::shared_ptr<api::ICdnConfig>> TelegramClient::get_cdn_config() {
    api::help_getCdnConfig req;
    co_return co_await api().help().getCdnConfig(req);
}

awaitable<std::shared_ptr<api::Ihelp_RecentMeUrls>> TelegramClient::get_recent_me_urls(
    const std::string& referer) {
    api::help_getRecentMeUrls req;
    req.referer = referer;
    co_return co_await api().help().getRecentMeUrls(req);
}

awaitable<std::shared_ptr<api::Ihelp_TermsOfServiceUpdate>>
TelegramClient::get_terms_of_service_update() {
    api::help_getTermsOfServiceUpdate req;
    co_return co_await api().help().getTermsOfServiceUpdate(req);
}

awaitable<bool> TelegramClient::accept_terms_of_service(const std::string& id_json) {
    api::help_acceptTermsOfService req;
    req.id = make_data_json(id_json);
    co_return co_await api().help().acceptTermsOfService(req);
}

awaitable<std::shared_ptr<api::Ihelp_DeepLinkInfo>> TelegramClient::get_deep_link_info(
    const std::string& path) {
    api::help_getDeepLinkInfo req;
    req.path = path;
    co_return co_await api().help().getDeepLinkInfo(req);
}

awaitable<std::shared_ptr<api::Ihelp_AppConfig>> TelegramClient::get_app_config(int32_t hash) {
    api::help_getAppConfig req;
    req.hash = hash;
    co_return co_await api().help().getAppConfig(req);
}

awaitable<bool> TelegramClient::save_app_log(
    const std::vector<std::shared_ptr<api::IInputAppEvent>>& events) {
    api::help_saveAppLog req;
    req.events = events;
    co_return co_await api().help().saveAppLog(req);
}

awaitable<std::shared_ptr<api::Ihelp_PassportConfig>> TelegramClient::get_passport_config(
    int32_t hash) {
    api::help_getPassportConfig req;
    req.hash = hash;
    co_return co_await api().help().getPassportConfig(req);
}

awaitable<std::shared_ptr<api::Ihelp_SupportName>> TelegramClient::get_support_name() {
    api::help_getSupportName req;
    co_return co_await api().help().getSupportName(req);
}

awaitable<std::shared_ptr<api::Ihelp_UserInfo>> TelegramClient::get_help_user_info(
    const std::string& user_peer) {
    api::help_getUserInfo req;
    req.user_id = co_await resolve_input_user_async(user_peer, "get_help_user_info");
    co_return co_await api().help().getUserInfo(req);
}

awaitable<std::shared_ptr<api::Ihelp_UserInfo>> TelegramClient::edit_help_user_info(
    const std::string& user_peer, const std::string& message, const MessageSendOptions& opts) {
    api::help_editUserInfo req;
    req.user_id = co_await resolve_input_user_async(user_peer, "edit_help_user_info");
    std::optional<std::vector<std::shared_ptr<api::IMessageEntity>>> entities;
    populate_text_and_entities(message, opts, req.message, entities);
    if (entities.has_value()) {
        req.entities = std::move(*entities);
    }
    co_return co_await api().help().editUserInfo(req);
}

awaitable<std::shared_ptr<api::Ihelp_PromoData>> TelegramClient::get_promo_data() {
    api::help_getPromoData req;
    co_return co_await api().help().getPromoData(req);
}

awaitable<bool> TelegramClient::hide_promo_data(const std::string& peer) {
    api::help_hidePromoData req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().help().hidePromoData(req);
}

awaitable<bool> TelegramClient::dismiss_suggestion(
    const std::string& peer, const std::string& suggestion) {
    api::help_dismissSuggestion req;
    req.peer = co_await resolve_peer_async(peer);
    req.suggestion = suggestion;
    co_return co_await api().help().dismissSuggestion(req);
}

awaitable<std::shared_ptr<api::Ihelp_CountriesList>> TelegramClient::get_countries_list(
    const std::string& lang_code, int32_t hash) {
    api::help_getCountriesList req;
    req.lang_code = lang_code;
    req.hash = hash;
    co_return co_await api().help().getCountriesList(req);
}

awaitable<std::shared_ptr<api::Ihelp_PremiumPromo>> TelegramClient::get_premium_promo() {
    api::help_getPremiumPromo req;
    co_return co_await api().help().getPremiumPromo(req);
}

awaitable<std::shared_ptr<api::Ihelp_PeerColors>> TelegramClient::get_peer_colors(int32_t hash) {
    api::help_getPeerColors req;
    req.hash = hash;
    co_return co_await api().help().getPeerColors(req);
}

awaitable<std::shared_ptr<api::Ihelp_PeerColors>> TelegramClient::get_peer_profile_colors(
    int32_t hash) {
    api::help_getPeerProfileColors req;
    req.hash = hash;
    co_return co_await api().help().getPeerProfileColors(req);
}

awaitable<std::shared_ptr<api::Ihelp_TimezonesList>> TelegramClient::get_timezones_list(
    int32_t hash) {
    api::help_getTimezonesList req;
    req.hash = hash;
    co_return co_await api().help().getTimezonesList(req);
}

awaitable<std::shared_ptr<api::Iauth_PasswordRecovery>>
TelegramClient::request_password_recovery() {
    api::auth_requestPasswordRecovery req;
    co_return co_await api().auth().requestPasswordRecovery(req);
}

awaitable<std::shared_ptr<api::Iauth_Authorization>> TelegramClient::recover_password(
    const std::string& code, std::shared_ptr<api::Iaccount_PasswordInputSettings> new_settings) {
    api::auth_recoverPassword req;
    req.code = code;
    if (new_settings) req.new_settings = std::move(new_settings);
    co_return co_await api().auth().recoverPassword(req);
}

awaitable<std::shared_ptr<api::Iauth_SentCode>> TelegramClient::resend_auth_code(
    const std::string& phone_number,
    const std::string& phone_code_hash,
    const std::optional<std::string>& reason) {
    api::auth_resendCode req;
    req.phone_number = phone_number;
    req.phone_code_hash = phone_code_hash;
    req.reason = reason;
    co_return co_await api().auth().resendCode(req);
}

awaitable<bool> TelegramClient::cancel_auth_code(
    const std::string& phone_number, const std::string& phone_code_hash) {
    api::auth_cancelCode req;
    req.phone_number = phone_number;
    req.phone_code_hash = phone_code_hash;
    co_return co_await api().auth().cancelCode(req);
}

awaitable<bool> TelegramClient::drop_temp_auth_keys(
    const std::vector<int64_t>& except_auth_keys) {
    api::auth_dropTempAuthKeys req;
    req.except_auth_keys = except_auth_keys;
    co_return co_await api().auth().dropTempAuthKeys(req);
}

awaitable<std::shared_ptr<api::Iauth_LoginToken>> TelegramClient::import_login_token(
    const std::vector<uint8_t>& token) {
    api::auth_importLoginToken req;
    req.token = token;
    co_return co_await api().auth().importLoginToken(req);
}

awaitable<bool> TelegramClient::check_recovery_password(const std::string& code) {
    api::auth_checkRecoveryPassword req;
    req.code = code;
    co_return co_await api().auth().checkRecoveryPassword(req);
}

awaitable<std::shared_ptr<api::Iauth_Authorization>>
TelegramClient::import_web_token_authorization(
    int32_t api_id, const std::string& api_hash, const std::string& web_auth_token) {
    api::auth_importWebTokenAuthorization req;
    req.api_id = api_id;
    req.api_hash = api_hash;
    req.web_auth_token = web_auth_token;
    co_return co_await api().auth().importWebTokenAuthorization(req);
}

awaitable<bool> TelegramClient::request_firebase_sms(
    const std::string& phone_number,
    const std::string& phone_code_hash,
    const std::optional<std::string>& safety_net_token,
    const std::optional<std::string>& play_integrity_token,
    const std::optional<std::string>& ios_push_secret) {
    api::auth_requestFirebaseSms req;
    req.phone_number = phone_number;
    req.phone_code_hash = phone_code_hash;
    req.safety_net_token = safety_net_token;
    req.play_integrity_token = play_integrity_token;
    req.ios_push_secret = ios_push_secret;
    co_return co_await api().auth().requestFirebaseSms(req);
}

awaitable<std::shared_ptr<api::Iauth_SentCode>> TelegramClient::reset_login_email(
    const std::string& phone_number, const std::string& phone_code_hash) {
    api::auth_resetLoginEmail req;
    req.phone_number = phone_number;
    req.phone_code_hash = phone_code_hash;
    co_return co_await api().auth().resetLoginEmail(req);
}

awaitable<bool> TelegramClient::report_missing_auth_code(
    const std::string& phone_number,
    const std::string& phone_code_hash,
    const std::string& mnc) {
    api::auth_reportMissingCode req;
    req.phone_number = phone_number;
    req.phone_code_hash = phone_code_hash;
    req.mnc = mnc;
    co_return co_await api().auth().reportMissingCode(req);
}

awaitable<std::shared_ptr<api::Iauth_SentCode>> TelegramClient::check_paid_auth(
    const std::string& phone_number, const std::string& phone_code_hash, int64_t form_id) {
    api::auth_checkPaidAuth req;
    req.phone_number = phone_number;
    req.phone_code_hash = phone_code_hash;
    req.form_id = form_id;
    co_return co_await api().auth().checkPaidAuth(req);
}

awaitable<std::shared_ptr<api::Iauth_PasskeyLoginOptions>> TelegramClient::init_passkey_login(
    int32_t api_id, const std::string& api_hash) {
    api::auth_initPasskeyLogin req;
    req.api_id = api_id;
    req.api_hash = api_hash;
    co_return co_await api().auth().initPasskeyLogin(req);
}

awaitable<std::shared_ptr<api::Iauth_Authorization>> TelegramClient::finish_passkey_login(
    std::shared_ptr<api::IInputPasskeyCredential> credential,
    std::optional<int32_t> from_dc_id,
    std::optional<int64_t> from_auth_key_id) {
    api::auth_finishPasskeyLogin req;
    req.credential = std::move(credential);
    req.from_dc_id = from_dc_id;
    req.from_auth_key_id = from_auth_key_id;
    co_return co_await api().auth().finishPasskeyLogin(req);
}

awaitable<std::shared_ptr<api::Ismsjobs_EligibilityToJoin>>
TelegramClient::is_eligible_for_sms_jobs() {
    api::smsjobs_isEligibleToJoin req;
    co_return co_await api().smsjobs().isEligibleToJoin(req);
}

awaitable<bool> TelegramClient::join_sms_jobs() {
    api::smsjobs_join req;
    co_return co_await api().smsjobs().join(req);
}

awaitable<bool> TelegramClient::leave_sms_jobs() {
    api::smsjobs_leave req;
    co_return co_await api().smsjobs().leave(req);
}

awaitable<bool> TelegramClient::update_sms_jobs_settings(bool allow_international) {
    api::smsjobs_updateSettings req;
    req.allow_international = allow_international;
    co_return co_await api().smsjobs().updateSettings(req);
}

awaitable<std::shared_ptr<api::Ismsjobs_Status>> TelegramClient::get_sms_jobs_status() {
    api::smsjobs_getStatus req;
    co_return co_await api().smsjobs().getStatus(req);
}

awaitable<std::shared_ptr<api::ISmsJob>> TelegramClient::get_sms_job(const std::string& job_id) {
    api::smsjobs_getSmsJob req;
    req.job_id = job_id;
    co_return co_await api().smsjobs().getSmsJob(req);
}

awaitable<bool> TelegramClient::finish_sms_job(
    const std::string& job_id, const std::optional<std::string>& error) {
    api::smsjobs_finishJob req;
    req.job_id = job_id;
    req.error = error;
    co_return co_await api().smsjobs().finishJob(req);
}

awaitable<std::shared_ptr<api::Ipayments_PaymentForm>> TelegramClient::get_payment_form(
    std::shared_ptr<api::IInputInvoice> invoice,
    const std::optional<std::string>& theme_params_json) {
    api::payments_getPaymentForm req;
    req.invoice = std::move(invoice);
    if (theme_params_json.has_value()) {
        req.theme_params = make_data_json(*theme_params_json);
    }
    co_return co_await api().payments().getPaymentForm(req);
}

awaitable<std::shared_ptr<api::Ipayments_PaymentReceipt>> TelegramClient::get_payment_receipt(
    const std::string& peer, int32_t msg_id) {
    api::payments_getPaymentReceipt req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    co_return co_await api().payments().getPaymentReceipt(req);
}

awaitable<std::shared_ptr<api::Ipayments_ValidatedRequestedInfo>>
TelegramClient::validate_requested_info(
    std::shared_ptr<api::IInputInvoice> invoice,
    std::shared_ptr<api::IPaymentRequestedInfo> info,
    bool save) {
    api::payments_validateRequestedInfo req;
    req.save = save;
    req.invoice = std::move(invoice);
    req.info = std::move(info);
    co_return co_await api().payments().validateRequestedInfo(req);
}

awaitable<std::shared_ptr<api::Ipayments_PaymentResult>> TelegramClient::send_payment_form(
    int64_t form_id,
    std::shared_ptr<api::IInputInvoice> invoice,
    std::shared_ptr<api::IInputPaymentCredentials> credentials,
    const std::optional<std::string>& requested_info_id,
    const std::optional<std::string>& shipping_option_id,
    std::optional<int64_t> tip_amount) {
    api::payments_sendPaymentForm req;
    req.form_id = form_id;
    req.invoice = std::move(invoice);
    req.requested_info_id = requested_info_id;
    req.shipping_option_id = shipping_option_id;
    req.credentials = std::move(credentials);
    req.tip_amount = tip_amount;
    co_return co_await api().payments().sendPaymentForm(req);
}

awaitable<std::shared_ptr<api::Ipayments_SavedInfo>> TelegramClient::get_saved_payment_info() {
    api::payments_getSavedInfo req;
    co_return co_await api().payments().getSavedInfo(req);
}

awaitable<bool> TelegramClient::clear_saved_payment_info(bool credentials, bool info) {
    api::payments_clearSavedInfo req;
    req.credentials = credentials;
    req.info = info;
    co_return co_await api().payments().clearSavedInfo(req);
}

awaitable<std::shared_ptr<api::Ipayments_BankCardData>> TelegramClient::get_bank_card_data(
    const std::string& card_number) {
    api::payments_getBankCardData req;
    req.number = card_number;
    co_return co_await api().payments().getBankCardData(req);
}

awaitable<std::shared_ptr<api::Ipayments_ExportedInvoice>> TelegramClient::export_invoice(
    std::shared_ptr<api::IInputMedia> invoice_media) {
    api::payments_exportInvoice req;
    req.invoice_media = std::move(invoice_media);
    co_return co_await api().payments().exportInvoice(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::assign_app_store_transaction(
    const std::vector<uint8_t>& receipt,
    std::shared_ptr<api::IInputStorePaymentPurpose> purpose) {
    api::payments_assignAppStoreTransaction req;
    req.receipt = receipt;
    req.purpose = std::move(purpose);
    co_return co_await api().payments().assignAppStoreTransaction(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::assign_play_market_transaction(
    const std::string& receipt_json,
    std::shared_ptr<api::IInputStorePaymentPurpose> purpose) {
    api::payments_assignPlayMarketTransaction req;
    req.receipt = make_data_json(receipt_json);
    req.purpose = std::move(purpose);
    co_return co_await api().payments().assignPlayMarketTransaction(req);
}

awaitable<std::vector<std::shared_ptr<api::IPremiumGiftCodeOption>>>
TelegramClient::get_premium_gift_code_options(const std::optional<std::string>& boost_peer) {
    api::payments_getPremiumGiftCodeOptions req;
    if (boost_peer.has_value() && !boost_peer->empty()) {
        req.boost_peer = co_await resolve_peer_async(*boost_peer);
    }
    co_return co_await api().payments().getPremiumGiftCodeOptions(req);
}

awaitable<std::shared_ptr<api::Ipayments_CheckedGiftCode>> TelegramClient::check_gift_code(
    const std::string& slug) {
    api::payments_checkGiftCode req;
    req.slug = slug;
    co_return co_await api().payments().checkGiftCode(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::apply_gift_code(
    const std::string& slug) {
    api::payments_applyGiftCode req;
    req.slug = slug;
    co_return co_await api().payments().applyGiftCode(req);
}

awaitable<std::shared_ptr<api::Ipayments_GiveawayInfo>> TelegramClient::get_giveaway_info(
    const std::string& peer, int32_t msg_id) {
    api::payments_getGiveawayInfo req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    co_return co_await api().payments().getGiveawayInfo(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::launch_prepaid_giveaway(
    const std::string& peer,
    int64_t giveaway_id,
    std::shared_ptr<api::IInputStorePaymentPurpose> purpose) {
    api::payments_launchPrepaidGiveaway req;
    req.peer = co_await resolve_peer_async(peer);
    req.giveaway_id = giveaway_id;
    req.purpose = std::move(purpose);
    co_return co_await api().payments().launchPrepaidGiveaway(req);
}

awaitable<std::vector<std::shared_ptr<api::IStarsTopupOption>>>
TelegramClient::get_stars_topup_options() {
    api::payments_getStarsTopupOptions req;
    co_return co_await api().payments().getStarsTopupOptions(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarsStatus>> TelegramClient::get_stars_transactions(
    const std::string& peer,
    const std::string& offset,
    int32_t limit,
    bool inbound,
    bool outbound,
    bool ascending,
    bool ton,
    const std::optional<std::string>& subscription_id) {
    api::payments_getStarsTransactions req;
    req.inbound = inbound;
    req.outbound = outbound;
    req.ascending = ascending;
    req.ton = ton;
    req.subscription_id = subscription_id;
    req.peer = co_await resolve_peer_async(peer);
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().payments().getStarsTransactions(req);
}

awaitable<std::shared_ptr<api::Ipayments_PaymentResult>> TelegramClient::send_stars_form(
    int64_t form_id, std::shared_ptr<api::IInputInvoice> invoice) {
    api::payments_sendStarsForm req;
    req.form_id = form_id;
    req.invoice = std::move(invoice);
    co_return co_await api().payments().sendStarsForm(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::refund_stars_charge(
    const std::string& user_peer, const std::string& charge_id) {
    api::payments_refundStarsCharge req;
    req.user_id = co_await resolve_input_user_async(user_peer, "refund_stars_charge");
    req.charge_id = charge_id;
    co_return co_await api().payments().refundStarsCharge(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarsRevenueStats>>
TelegramClient::get_stars_revenue_stats(const std::string& peer, bool dark, bool ton) {
    api::payments_getStarsRevenueStats req;
    req.dark = dark;
    req.ton = ton;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().payments().getStarsRevenueStats(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarsRevenueWithdrawalUrl>>
TelegramClient::get_stars_revenue_withdrawal_url(
    const std::string& peer,
    const std::string& password,
    std::optional<int64_t> amount,
    bool ton) {
    api::payments_getStarsRevenueWithdrawalUrl req;
    req.ton = ton;
    req.peer = co_await resolve_peer_async(peer);
    req.amount = amount;
    req.password = co_await build_srp_password_async(password);
    co_return co_await api().payments().getStarsRevenueWithdrawalUrl(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarsRevenueAdsAccountUrl>>
TelegramClient::get_stars_revenue_ads_account_url(const std::string& peer) {
    api::payments_getStarsRevenueAdsAccountUrl req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().payments().getStarsRevenueAdsAccountUrl(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarsStatus>> TelegramClient::get_stars_transactions_by_id(
    const std::string& peer,
    const std::vector<std::shared_ptr<api::IInputStarsTransaction>>& ids,
    bool ton) {
    api::payments_getStarsTransactionsByID req;
    req.ton = ton;
    req.peer = co_await resolve_peer_async(peer);
    req.id = ids;
    co_return co_await api().payments().getStarsTransactionsByID(req);
}

awaitable<std::vector<std::shared_ptr<api::IStarsGiftOption>>>
TelegramClient::get_stars_gift_options(const std::optional<std::string>& user_peer) {
    api::payments_getStarsGiftOptions req;
    if (user_peer.has_value() && !user_peer->empty()) {
        req.user_id = co_await resolve_input_user_async(*user_peer, "get_stars_gift_options");
    }
    co_return co_await api().payments().getStarsGiftOptions(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarsStatus>> TelegramClient::get_stars_subscriptions(
    const std::string& peer, const std::string& offset, bool missing_balance) {
    api::payments_getStarsSubscriptions req;
    req.missing_balance = missing_balance;
    req.peer = co_await resolve_peer_async(peer);
    req.offset = offset;
    co_return co_await api().payments().getStarsSubscriptions(req);
}

awaitable<bool> TelegramClient::change_stars_subscription(
    const std::string& peer, const std::string& subscription_id, std::optional<bool> canceled) {
    api::payments_changeStarsSubscription req;
    req.peer = co_await resolve_peer_async(peer);
    req.subscription_id = subscription_id;
    req.canceled = canceled;
    co_return co_await api().payments().changeStarsSubscription(req);
}

awaitable<bool> TelegramClient::fulfill_stars_subscription(
    const std::string& peer, const std::string& subscription_id) {
    api::payments_fulfillStarsSubscription req;
    req.peer = co_await resolve_peer_async(peer);
    req.subscription_id = subscription_id;
    co_return co_await api().payments().fulfillStarsSubscription(req);
}

awaitable<std::vector<std::shared_ptr<api::IStarsGiveawayOption>>>
TelegramClient::get_stars_giveaway_options() {
    api::payments_getStarsGiveawayOptions req;
    co_return co_await api().payments().getStarsGiveawayOptions(req);
}

awaitable<bool> TelegramClient::save_star_gift(
    std::shared_ptr<api::IInputSavedStarGift> stargift, bool unsave) {
    api::payments_saveStarGift req;
    req.unsave = unsave;
    req.stargift = std::move(stargift);
    co_return co_await api().payments().saveStarGift(req);
}

awaitable<bool> TelegramClient::convert_star_gift(
    std::shared_ptr<api::IInputSavedStarGift> stargift) {
    api::payments_convertStarGift req;
    req.stargift = std::move(stargift);
    co_return co_await api().payments().convertStarGift(req);
}

awaitable<bool> TelegramClient::bot_cancel_stars_subscription(
    const std::string& user_peer, const std::string& charge_id, bool restore) {
    api::payments_botCancelStarsSubscription req;
    req.restore = restore;
    req.user_id = co_await resolve_input_user_async(user_peer, "bot_cancel_stars_subscription");
    req.charge_id = charge_id;
    co_return co_await api().payments().botCancelStarsSubscription(req);
}

awaitable<std::shared_ptr<api::Ipayments_ConnectedStarRefBots>>
TelegramClient::get_connected_star_ref_bots(
    const std::string& peer,
    std::optional<int32_t> offset_date,
    const std::optional<std::string>& offset_link,
    int32_t limit) {
    api::payments_getConnectedStarRefBots req;
    req.peer = co_await resolve_peer_async(peer);
    req.offset_date = offset_date;
    req.offset_link = offset_link;
    req.limit = limit;
    co_return co_await api().payments().getConnectedStarRefBots(req);
}

awaitable<std::shared_ptr<api::Ipayments_ConnectedStarRefBots>>
TelegramClient::get_connected_star_ref_bot(
    const std::string& peer, const std::string& bot_peer) {
    api::payments_getConnectedStarRefBot req;
    req.peer = co_await resolve_peer_async(peer);
    req.bot = co_await resolve_input_user_async(bot_peer, "get_connected_star_ref_bot");
    co_return co_await api().payments().getConnectedStarRefBot(req);
}

awaitable<std::shared_ptr<api::Ipayments_SuggestedStarRefBots>>
TelegramClient::get_suggested_star_ref_bots(
    const std::string& peer,
    const std::string& offset,
    int32_t limit,
    bool order_by_revenue,
    bool order_by_date) {
    api::payments_getSuggestedStarRefBots req;
    req.order_by_revenue = order_by_revenue;
    req.order_by_date = order_by_date;
    req.peer = co_await resolve_peer_async(peer);
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().payments().getSuggestedStarRefBots(req);
}

awaitable<std::shared_ptr<api::Ipayments_ConnectedStarRefBots>>
TelegramClient::connect_star_ref_bot(const std::string& peer, const std::string& bot_peer) {
    api::payments_connectStarRefBot req;
    req.peer = co_await resolve_peer_async(peer);
    req.bot = co_await resolve_input_user_async(bot_peer, "connect_star_ref_bot");
    co_return co_await api().payments().connectStarRefBot(req);
}

awaitable<std::shared_ptr<api::Ipayments_ConnectedStarRefBots>>
TelegramClient::edit_connected_star_ref_bot(
    const std::string& peer, const std::string& link, bool revoked) {
    api::payments_editConnectedStarRefBot req;
    req.revoked = revoked;
    req.peer = co_await resolve_peer_async(peer);
    req.link = link;
    co_return co_await api().payments().editConnectedStarRefBot(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftUpgradePreview>>
TelegramClient::get_star_gift_upgrade_preview(int64_t gift_id) {
    api::payments_getStarGiftUpgradePreview req;
    req.gift_id = gift_id;
    co_return co_await api().payments().getStarGiftUpgradePreview(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::upgrade_star_gift(
    std::shared_ptr<api::IInputSavedStarGift> stargift, bool keep_original_details) {
    api::payments_upgradeStarGift req;
    req.keep_original_details = keep_original_details;
    req.stargift = std::move(stargift);
    co_return co_await api().payments().upgradeStarGift(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::transfer_star_gift(
    std::shared_ptr<api::IInputSavedStarGift> stargift, const std::string& to_peer) {
    api::payments_transferStarGift req;
    req.stargift = std::move(stargift);
    req.to_id = co_await resolve_peer_async(to_peer);
    co_return co_await api().payments().transferStarGift(req);
}

awaitable<std::shared_ptr<api::Ipayments_UniqueStarGift>> TelegramClient::get_unique_star_gift(
    const std::string& slug) {
    api::payments_getUniqueStarGift req;
    req.slug = slug;
    co_return co_await api().payments().getUniqueStarGift(req);
}

awaitable<std::shared_ptr<api::Ipayments_SavedStarGifts>> TelegramClient::get_saved_star_gifts(
    const std::string& peer,
    const std::string& offset,
    int32_t limit,
    std::optional<int32_t> collection_id,
    bool exclude_unsaved,
    bool exclude_saved,
    bool exclude_unlimited,
    bool exclude_unique,
    bool sort_by_value,
    bool exclude_upgradable,
    bool exclude_unupgradable,
    bool peer_color_available,
    bool exclude_hosted) {
    api::payments_getSavedStarGifts req;
    req.exclude_unsaved = exclude_unsaved;
    req.exclude_saved = exclude_saved;
    req.exclude_unlimited = exclude_unlimited;
    req.exclude_unique = exclude_unique;
    req.sort_by_value = sort_by_value;
    req.exclude_upgradable = exclude_upgradable;
    req.exclude_unupgradable = exclude_unupgradable;
    req.peer_color_available = peer_color_available;
    req.exclude_hosted = exclude_hosted;
    req.peer = co_await resolve_peer_async(peer);
    req.collection_id = collection_id;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().payments().getSavedStarGifts(req);
}

awaitable<std::shared_ptr<api::Ipayments_SavedStarGifts>> TelegramClient::get_saved_star_gift(
    const std::vector<std::shared_ptr<api::IInputSavedStarGift>>& stargifts) {
    api::payments_getSavedStarGift req;
    req.stargift = stargifts;
    co_return co_await api().payments().getSavedStarGift(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftWithdrawalUrl>>
TelegramClient::get_star_gift_withdrawal_url(
    std::shared_ptr<api::IInputSavedStarGift> stargift, const std::vector<uint8_t>& tmp_password) {
    api::payments_getStarGiftWithdrawalUrl req;
    req.stargift = std::move(stargift);
    req.tmp_password = tmp_password;
    co_return co_await api().payments().getStarGiftWithdrawalUrl(req);
}

awaitable<bool> TelegramClient::toggle_chat_star_gift_notifications(
    const std::string& peer, bool enabled) {
    api::payments_toggleChatStarGiftNotifications req;
    req.enabled = enabled;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().payments().toggleChatStarGiftNotifications(req);
}

awaitable<bool> TelegramClient::toggle_star_gifts_pinned_to_top(
    const std::string& peer,
    const std::vector<std::shared_ptr<api::IInputSavedStarGift>>& stargifts) {
    api::payments_toggleStarGiftsPinnedToTop req;
    req.peer = co_await resolve_peer_async(peer);
    req.stargift = stargifts;
    co_return co_await api().payments().toggleStarGiftsPinnedToTop(req);
}

awaitable<bool> TelegramClient::can_purchase_store(
    std::shared_ptr<api::IInputStorePaymentPurpose> purpose) {
    api::payments_canPurchaseStore req;
    req.purpose = std::move(purpose);
    co_return co_await api().payments().canPurchaseStore(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::update_star_gift_price(
    std::shared_ptr<api::IInputSavedStarGift> stargift,
    std::shared_ptr<api::IStarsAmount> resell_amount) {
    api::payments_updateStarGiftPrice req;
    req.stargift = std::move(stargift);
    req.resell_amount = std::move(resell_amount);
    co_return co_await api().payments().updateStarGiftPrice(req);
}

awaitable<std::shared_ptr<api::IStarGiftCollection>> TelegramClient::create_star_gift_collection(
    const std::string& peer,
    const std::string& title,
    const std::vector<std::shared_ptr<api::IInputSavedStarGift>>& stargifts) {
    api::payments_createStarGiftCollection req;
    req.peer = co_await resolve_peer_async(peer);
    req.title = title;
    req.stargift = stargifts;
    co_return co_await api().payments().createStarGiftCollection(req);
}

awaitable<std::shared_ptr<api::IStarGiftCollection>> TelegramClient::update_star_gift_collection(
    const std::string& peer,
    int32_t collection_id,
    const std::optional<std::string>& title,
    const std::optional<std::vector<std::shared_ptr<api::IInputSavedStarGift>>>& delete_stargift,
    const std::optional<std::vector<std::shared_ptr<api::IInputSavedStarGift>>>& add_stargift,
    const std::optional<std::vector<std::shared_ptr<api::IInputSavedStarGift>>>& order) {
    api::payments_updateStarGiftCollection req;
    req.peer = co_await resolve_peer_async(peer);
    req.collection_id = collection_id;
    req.title = title;
    req.delete_stargift = delete_stargift;
    req.add_stargift = add_stargift;
    req.order = order;
    co_return co_await api().payments().updateStarGiftCollection(req);
}

awaitable<bool> TelegramClient::reorder_star_gift_collections(
    const std::string& peer, const std::vector<int32_t>& order) {
    api::payments_reorderStarGiftCollections req;
    req.peer = co_await resolve_peer_async(peer);
    req.order = order;
    co_return co_await api().payments().reorderStarGiftCollections(req);
}

awaitable<bool> TelegramClient::delete_star_gift_collection(
    const std::string& peer, int32_t collection_id) {
    api::payments_deleteStarGiftCollection req;
    req.peer = co_await resolve_peer_async(peer);
    req.collection_id = collection_id;
    co_return co_await api().payments().deleteStarGiftCollection(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftCollections>>
TelegramClient::get_star_gift_collections(const std::string& peer, int64_t hash) {
    api::payments_getStarGiftCollections req;
    req.peer = co_await resolve_peer_async(peer);
    req.hash = hash;
    co_return co_await api().payments().getStarGiftCollections(req);
}

awaitable<std::shared_ptr<api::Ipayments_UniqueStarGiftValueInfo>>
TelegramClient::get_unique_star_gift_value_info(const std::string& slug) {
    api::payments_getUniqueStarGiftValueInfo req;
    req.slug = slug;
    co_return co_await api().payments().getUniqueStarGiftValueInfo(req);
}

awaitable<std::shared_ptr<api::Ipayments_CheckCanSendGiftResult>>
TelegramClient::check_can_send_gift(int64_t gift_id) {
    api::payments_checkCanSendGift req;
    req.gift_id = gift_id;
    co_return co_await api().payments().checkCanSendGift(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftAuctionState>>
TelegramClient::get_star_gift_auction_state(
    std::shared_ptr<api::IInputStarGiftAuction> auction, int32_t version) {
    api::payments_getStarGiftAuctionState req;
    req.auction = std::move(auction);
    req.version = version;
    co_return co_await api().payments().getStarGiftAuctionState(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftAuctionAcquiredGifts>>
TelegramClient::get_star_gift_auction_acquired_gifts(int64_t gift_id) {
    api::payments_getStarGiftAuctionAcquiredGifts req;
    req.gift_id = gift_id;
    co_return co_await api().payments().getStarGiftAuctionAcquiredGifts(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftActiveAuctions>>
TelegramClient::get_star_gift_active_auctions(int64_t hash) {
    api::payments_getStarGiftActiveAuctions req;
    req.hash = hash;
    co_return co_await api().payments().getStarGiftActiveAuctions(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::resolve_star_gift_offer(
    int32_t offer_msg_id, bool decline) {
    api::payments_resolveStarGiftOffer req;
    req.decline = decline;
    req.offer_msg_id = offer_msg_id;
    co_return co_await api().payments().resolveStarGiftOffer(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_star_gift_offer(
    const std::string& peer,
    const std::string& slug,
    std::shared_ptr<api::IStarsAmount> price,
    int32_t duration,
    std::optional<int64_t> allow_paid_stars) {
    api::payments_sendStarGiftOffer req;
    req.peer = co_await resolve_peer_async(peer);
    req.slug = slug;
    req.price = std::move(price);
    req.duration = duration;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.allow_paid_stars = allow_paid_stars;
    co_return co_await api().payments().sendStarGiftOffer(req);
}

awaitable<std::shared_ptr<api::Ipayments_StarGiftUpgradeAttributes>>
TelegramClient::get_star_gift_upgrade_attributes(int64_t gift_id) {
    api::payments_getStarGiftUpgradeAttributes req;
    req.gift_id = gift_id;
    co_return co_await api().payments().getStarGiftUpgradeAttributes(req);
}

awaitable<std::shared_ptr<api::Ipayments_SavedStarGifts>> TelegramClient::get_craft_star_gifts(
    int64_t gift_id, const std::string& offset, int32_t limit) {
    api::payments_getCraftStarGifts req;
    req.gift_id = gift_id;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().payments().getCraftStarGifts(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::craft_star_gift(
    const std::vector<std::shared_ptr<api::IInputSavedStarGift>>& stargifts) {
    api::payments_craftStarGift req;
    req.stargift = stargifts;
    co_return co_await api().payments().craftStarGift(req);
}

awaitable<bool> TelegramClient::report_peer_spam(const std::string& peer) {
    api::messages_reportSpam req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().messages().reportSpam(req);
}

awaitable<std::shared_ptr<api::Imessages_PeerSettings>> TelegramClient::get_peer_settings(
    const std::string& peer) {
    api::messages_getPeerSettings req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().messages().getPeerSettings(req);
}

awaitable<std::shared_ptr<api::Imessages_AffectedMessages>> TelegramClient::read_message_contents(
    const std::vector<int32_t>& msg_ids) {
    api::messages_readMessageContents req;
    req.id = msg_ids;
    co_return co_await api().messages().readMessageContents(req);
}

awaitable<std::shared_ptr<api::Imessages_WebPagePreview>> TelegramClient::get_web_page_preview(
    const std::string& message, const MessageSendOptions& opts) {
    api::messages_getWebPagePreview req;
    populate_text_and_entities(message, opts, req.message, req.entities);
    co_return co_await api().messages().getWebPagePreview(req);
}

awaitable<std::shared_ptr<api::Imessages_WebPage>> TelegramClient::get_web_page(
    const std::string& url, int32_t hash) {
    api::messages_getWebPage req;
    req.url = url;
    req.hash = hash;
    co_return co_await api().messages().getWebPage(req);
}

awaitable<std::shared_ptr<api::Imessages_StickerSetInstallResult>>
TelegramClient::install_sticker_set(const std::string& short_name, bool archived) {
    api::messages_installStickerSet req;
    req.stickerset = make_input_sticker_set(short_name);
    req.archived = archived;
    co_return co_await api().messages().installStickerSet(req);
}

awaitable<bool> TelegramClient::uninstall_sticker_set(const std::string& short_name) {
    api::messages_uninstallStickerSet req;
    req.stickerset = make_input_sticker_set(short_name);
    co_return co_await api().messages().uninstallStickerSet(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::start_bot(
    const std::string& bot_peer, const std::string& peer, const std::string& start_param) {
    api::messages_startBot req;
    req.bot = co_await resolve_input_user_async(bot_peer, "start_bot");
    req.peer = co_await resolve_peer_async(peer);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.start_param = start_param;
    co_return co_await api().messages().startBot(req);
}

awaitable<bool> TelegramClient::edit_chat_admin(
    int64_t chat_id, const std::string& user_peer, bool is_admin) {
    api::messages_editChatAdmin req;
    req.chat_id = chat_id;
    req.user_id = co_await resolve_input_user_async(user_peer, "edit_chat_admin");
    req.is_admin = is_admin;
    co_return co_await api().messages().editChatAdmin(req);
}

awaitable<std::shared_ptr<api::Imessages_MessageEditData>> TelegramClient::get_message_edit_data(
    const std::string& peer, int32_t msg_id) {
    api::messages_getMessageEditData req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    co_return co_await api().messages().getMessageEditData(req);
}

awaitable<std::shared_ptr<api::Imessages_BotCallbackAnswer>>
TelegramClient::get_bot_callback_answer(
    const std::string& peer,
    int32_t msg_id,
    const std::optional<std::vector<uint8_t>>& data,
    bool game,
    const std::string& password) {
    api::messages_getBotCallbackAnswer req;
    req.game = game;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.data = data;
    if (!password.empty()) {
        req.password = co_await build_srp_password_async(password);
    }
    co_return co_await api().messages().getBotCallbackAnswer(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_all_drafts() {
    api::messages_getAllDrafts req;
    co_return co_await api().messages().getAllDrafts(req);
}

awaitable<bool> TelegramClient::clear_all_drafts() {
    api::messages_clearAllDrafts req;
    co_return co_await api().messages().clearAllDrafts(req);
}

awaitable<std::shared_ptr<api::Imessages_FeaturedStickers>>
TelegramClient::get_featured_stickers(int64_t hash) {
    api::messages_getFeaturedStickers req;
    req.hash = hash;
    co_return co_await api().messages().getFeaturedStickers(req);
}

awaitable<std::shared_ptr<api::Imessages_FavedStickers>> TelegramClient::get_faved_stickers(
    int64_t hash) {
    api::messages_getFavedStickers req;
    req.hash = hash;
    co_return co_await api().messages().getFavedStickers(req);
}

awaitable<std::vector<std::shared_ptr<api::IStickerSetCovered>>>
TelegramClient::get_attached_document_stickers(const std::shared_ptr<api::IDocument>& doc) {
    api::messages_getAttachedStickers req;
    auto media = std::make_shared<api::inputStickeredMediaDocument>();
    media->id = make_input_document(doc, "get_attached_document_stickers");
    req.media = std::move(media);
    co_return co_await api().messages().getAttachedStickers(req);
}

awaitable<std::vector<std::shared_ptr<api::IStickerSetCovered>>>
TelegramClient::get_attached_photo_stickers(const std::shared_ptr<api::IPhoto>& photo) {
    api::messages_getAttachedStickers req;
    auto media = std::make_shared<api::inputStickeredMediaPhoto>();
    media->id = make_input_photo(photo, "get_attached_photo_stickers");
    req.media = std::move(media);
    co_return co_await api().messages().getAttachedStickers(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_game_score(
    const std::string& peer,
    int32_t msg_id,
    const std::string& user_peer,
    int32_t score,
    bool edit_message,
    bool force) {
    api::messages_setGameScore req;
    req.edit_message = edit_message;
    req.force = force;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.user_id = co_await resolve_input_user_async(user_peer, "set_game_score");
    req.score = score;
    co_return co_await api().messages().setGameScore(req);
}

awaitable<std::shared_ptr<api::Imessages_HighScores>> TelegramClient::get_game_high_scores(
    const std::string& peer, int32_t msg_id, const std::string& user_peer) {
    api::messages_getGameHighScores req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.user_id = co_await resolve_input_user_async(user_peer, "get_game_high_scores");
    co_return co_await api().messages().getGameHighScores(req);
}

awaitable<bool> TelegramClient::set_bot_shipping_results(
    int64_t query_id,
    const std::optional<std::vector<std::shared_ptr<api::IShippingOption>>>& shipping_options,
    const std::optional<std::string>& error) {
    api::messages_setBotShippingResults req;
    req.query_id = query_id;
    req.shipping_options = shipping_options;
    req.error = error;
    co_return co_await api().messages().setBotShippingResults(req);
}

awaitable<bool> TelegramClient::set_bot_precheckout_results(
    int64_t query_id, bool success, const std::optional<std::string>& error) {
    api::messages_setBotPrecheckoutResults req;
    req.success = success;
    req.query_id = query_id;
    req.error = error;
    co_return co_await api().messages().setBotPrecheckoutResults(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_screenshot_notification(
    const std::string& peer, int32_t reply_to_msg_id) {
    api::messages_sendScreenshotNotification req;
    req.peer = co_await resolve_peer_async(peer);
    auto reply_to = std::make_shared<api::inputReplyToMessage>();
    reply_to->reply_to_msg_id = reply_to_msg_id;
    req.reply_to = std::move(reply_to);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    co_return co_await api().messages().sendScreenshotNotification(req);
}

awaitable<std::shared_ptr<api::IChatOnlines>> TelegramClient::get_chat_onlines(
    const std::string& peer) {
    api::messages_getOnlines req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().messages().getOnlines(req);
}

awaitable<std::shared_ptr<api::Imessages_Messages>> TelegramClient::get_scheduled_messages(
    const std::string& peer, const std::vector<int32_t>& msg_ids) {
    api::messages_getScheduledMessages req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_ids;
    co_return co_await api().messages().getScheduledMessages(req);
}

awaitable<std::shared_ptr<api::Imessages_VotesList>> TelegramClient::get_poll_votes(
    const std::string& peer,
    int32_t msg_id,
    const std::optional<std::vector<uint8_t>>& option,
    const std::optional<std::string>& offset,
    int32_t limit) {
    api::messages_getPollVotes req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.option = option;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().messages().getPollVotes(req);
}

awaitable<std::shared_ptr<api::Imessages_AvailableReactions>>
TelegramClient::get_available_reactions(int32_t hash) {
    api::messages_getAvailableReactions req;
    req.hash = hash;
    co_return co_await api().messages().getAvailableReactions(req);
}

awaitable<bool> TelegramClient::set_default_reaction(std::shared_ptr<api::IReaction> reaction) {
    api::messages_setDefaultReaction req;
    req.reaction = std::move(reaction);
    co_return co_await api().messages().setDefaultReaction(req);
}

awaitable<bool> TelegramClient::rate_transcribed_audio(
    const std::string& peer, int32_t msg_id, int64_t transcription_id, bool good) {
    api::messages_rateTranscribedAudio req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.transcription_id = transcription_id;
    req.good = good;
    co_return co_await api().messages().rateTranscribedAudio(req);
}

awaitable<std::shared_ptr<api::Imessages_AllStickers>> TelegramClient::get_emoji_stickers(
    int64_t hash) {
    api::messages_getEmojiStickers req;
    req.hash = hash;
    co_return co_await api().messages().getEmojiStickers(req);
}

awaitable<std::shared_ptr<api::IEmojiList>> TelegramClient::search_custom_emoji(
    const std::string& emoticon, int64_t hash) {
    api::messages_searchCustomEmoji req;
    req.emoticon = emoticon;
    req.hash = hash;
    co_return co_await api().messages().searchCustomEmoji(req);
}

awaitable<bool> TelegramClient::set_default_history_ttl(int32_t period_seconds) {
    api::messages_setDefaultHistoryTTL req;
    req.period = period_seconds;
    co_return co_await api().messages().setDefaultHistoryTTL(req);
}

awaitable<std::shared_ptr<api::IDefaultHistoryTTL>> TelegramClient::get_default_history_ttl() {
    api::messages_getDefaultHistoryTTL req;
    co_return co_await api().messages().getDefaultHistoryTTL(req);
}

awaitable<bool> TelegramClient::toggle_peer_translations(const std::string& peer, bool disabled) {
    api::messages_togglePeerTranslations req;
    req.disabled = disabled;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().messages().togglePeerTranslations(req);
}

awaitable<std::shared_ptr<api::IOutboxReadDate>> TelegramClient::get_outbox_read_date(
    const std::string& peer, int32_t msg_id) {
    api::messages_getOutboxReadDate req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    co_return co_await api().messages().getOutboxReadDate(req);
}

awaitable<std::shared_ptr<api::Imessages_QuickReplies>> TelegramClient::get_quick_replies(
    int64_t hash) {
    api::messages_getQuickReplies req;
    req.hash = hash;
    co_return co_await api().messages().getQuickReplies(req);
}

awaitable<bool> TelegramClient::check_quick_reply_shortcut(const std::string& shortcut) {
    api::messages_checkQuickReplyShortcut req;
    req.shortcut = shortcut;
    co_return co_await api().messages().checkQuickReplyShortcut(req);
}

awaitable<bool> TelegramClient::edit_quick_reply_shortcut(
    int32_t shortcut_id, const std::string& shortcut) {
    api::messages_editQuickReplyShortcut req;
    req.shortcut_id = shortcut_id;
    req.shortcut = shortcut;
    co_return co_await api().messages().editQuickReplyShortcut(req);
}

awaitable<bool> TelegramClient::delete_quick_reply_shortcut(int32_t shortcut_id) {
    api::messages_deleteQuickReplyShortcut req;
    req.shortcut_id = shortcut_id;
    co_return co_await api().messages().deleteQuickReplyShortcut(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_quick_reply_messages(
    const std::string& peer, int32_t shortcut_id, const std::vector<int32_t>& msg_ids) {
    api::messages_sendQuickReplyMessages req;
    req.peer = co_await resolve_peer_async(peer);
    req.shortcut_id = shortcut_id;
    req.id = msg_ids;
    req.random_id.reserve(msg_ids.size());
    for (size_t i = 0; i < msg_ids.size(); ++i) {
        req.random_id.push_back(static_cast<int64_t>(crypto::random_uint64()));
    }
    co_return co_await api().messages().sendQuickReplyMessages(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::delete_quick_reply_messages(
    int32_t shortcut_id, const std::vector<int32_t>& msg_ids) {
    api::messages_deleteQuickReplyMessages req;
    req.shortcut_id = shortcut_id;
    req.id = msg_ids;
    co_return co_await api().messages().deleteQuickReplyMessages(req);
}

awaitable<std::shared_ptr<api::Imessages_AvailableEffects>>
TelegramClient::get_available_effects(int32_t hash) {
    api::messages_getAvailableEffects req;
    req.hash = hash;
    co_return co_await api().messages().getAvailableEffects(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_fact_check(
    const std::string& peer, int32_t msg_id, const std::string& text_html) {
    api::messages_editFactCheck req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.text = make_text_with_entities_from_html(text_html);
    co_return co_await api().messages().editFactCheck(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::delete_fact_check(
    const std::string& peer, int32_t msg_id) {
    api::messages_deleteFactCheck req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    co_return co_await api().messages().deleteFactCheck(req);
}

awaitable<std::vector<std::shared_ptr<api::IInputDialogPeer>>>
TelegramClient::resolve_dialog_peers_async(const std::vector<std::string>& peers) {
    std::vector<std::shared_ptr<api::IInputDialogPeer>> out;
    out.reserve(peers.size());
    for (const auto& p : peers) {
        out.push_back(make_input_dialog_peer(co_await resolve_peer_async(p)));
    }
    co_return out;
}

awaitable<std::shared_ptr<api::Iauth_FirebasePnvIntent>>
TelegramClient::init_firebase_pnv_login(
    int32_t api_id,
    const std::string& api_hash,
    const std::optional<std::vector<int64_t>>& except_ids) {
    api::auth_initFirebasePnvLogin req;
    req.except_ids = except_ids;
    req.api_id = api_id;
    req.api_hash = api_hash;
    co_return co_await api().auth().initFirebasePnvLogin(req);
}

awaitable<std::shared_ptr<api::Iauth_Authorization>>
TelegramClient::finish_firebase_pnv_login(const std::string& google_token) {
    api::auth_finishFirebasePnvLogin req;
    req.google_token = google_token;
    co_return co_await api().auth().finishFirebasePnvLogin(req);
}

awaitable<std::shared_ptr<api::Iauth_Authorization>> TelegramClient::firebase_pnv_sign_up(
    const std::string& first_name, const std::string& last_name, bool no_joined_notifications) {
    api::auth_firebasePnvSignUp req;
    req.no_joined_notifications = no_joined_notifications;
    req.first_name = first_name;
    req.last_name = last_name;
    co_return co_await api().auth().firebasePnvSignUp(req);
}

awaitable<std::vector<std::shared_ptr<api::IReceivedNotifyMessage>>>
TelegramClient::received_messages(int32_t max_id) {
    api::messages_receivedMessages req;
    req.max_id = max_id;
    co_return co_await api().messages().receivedMessages(req);
}

awaitable<std::shared_ptr<api::Imessages_Chats>> TelegramClient::get_chats_by_ids(
    const std::vector<int64_t>& chat_ids) {
    api::messages_getChats req;
    req.id = chat_ids;
    co_return co_await api().messages().getChats(req);
}

awaitable<std::shared_ptr<api::Imessages_InvitedUsers>> TelegramClient::add_basic_chat_user(
    int64_t chat_id, const std::string& user_peer, int32_t fwd_limit) {
    api::messages_addChatUser req;
    req.chat_id = chat_id;
    req.user_id = co_await resolve_input_user_async(user_peer, "add_basic_chat_user");
    req.fwd_limit = fwd_limit;
    co_return co_await api().messages().addChatUser(req);
}

awaitable<std::shared_ptr<api::Imessages_DhConfig>> TelegramClient::get_dh_config(
    int32_t version, int32_t random_length) {
    api::messages_getDhConfig req;
    req.version = version;
    req.random_length = random_length;
    co_return co_await api().messages().getDhConfig(req);
}

awaitable<std::shared_ptr<api::IEncryptedChat>> TelegramClient::request_encryption(
    const std::string& user_peer, int32_t random_id, const std::vector<uint8_t>& g_a) {
    api::messages_requestEncryption req;
    req.user_id = co_await resolve_input_user_async(user_peer, "request_encryption");
    req.random_id = random_id;
    req.g_a = g_a;
    co_return co_await api().messages().requestEncryption(req);
}

awaitable<std::shared_ptr<api::IEncryptedChat>> TelegramClient::accept_encryption(
    int32_t chat_id,
    int64_t access_hash,
    const std::vector<uint8_t>& g_b,
    int64_t key_fingerprint) {
    api::messages_acceptEncryption req;
    req.peer = make_input_encrypted_chat(chat_id, access_hash);
    req.g_b = g_b;
    req.key_fingerprint = key_fingerprint;
    co_return co_await api().messages().acceptEncryption(req);
}

awaitable<bool> TelegramClient::discard_encryption(int32_t chat_id, bool delete_history) {
    api::messages_discardEncryption req;
    req.delete_history = delete_history;
    req.chat_id = chat_id;
    co_return co_await api().messages().discardEncryption(req);
}

awaitable<bool> TelegramClient::set_encrypted_typing(
    int32_t chat_id, int64_t access_hash, bool typing) {
    api::messages_setEncryptedTyping req;
    req.peer = make_input_encrypted_chat(chat_id, access_hash);
    req.typing = typing;
    co_return co_await api().messages().setEncryptedTyping(req);
}

awaitable<bool> TelegramClient::read_encrypted_history(
    int32_t chat_id, int64_t access_hash, int32_t max_date) {
    api::messages_readEncryptedHistory req;
    req.peer = make_input_encrypted_chat(chat_id, access_hash);
    req.max_date = max_date;
    co_return co_await api().messages().readEncryptedHistory(req);
}

awaitable<std::shared_ptr<api::Imessages_SentEncryptedMessage>>
TelegramClient::send_encrypted_message(
    int32_t chat_id, int64_t access_hash, const std::vector<uint8_t>& data, bool silent) {
    api::messages_sendEncrypted req;
    req.silent = silent;
    req.peer = make_input_encrypted_chat(chat_id, access_hash);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.data = data;
    co_return co_await api().messages().sendEncrypted(req);
}

awaitable<std::shared_ptr<api::Imessages_SentEncryptedMessage>>
TelegramClient::send_encrypted_file(
    int32_t chat_id,
    int64_t access_hash,
    const std::vector<uint8_t>& data,
    std::shared_ptr<api::IInputEncryptedFile> file,
    bool silent) {
    api::messages_sendEncryptedFile req;
    req.silent = silent;
    req.peer = make_input_encrypted_chat(chat_id, access_hash);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.data = data;
    req.file = std::move(file);
    co_return co_await api().messages().sendEncryptedFile(req);
}

awaitable<std::shared_ptr<api::Imessages_SentEncryptedMessage>>
TelegramClient::send_encrypted_service(
    int32_t chat_id, int64_t access_hash, const std::vector<uint8_t>& data) {
    api::messages_sendEncryptedService req;
    req.peer = make_input_encrypted_chat(chat_id, access_hash);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.data = data;
    co_return co_await api().messages().sendEncryptedService(req);
}

awaitable<std::vector<int64_t>> TelegramClient::received_queue(int32_t max_qts) {
    api::messages_receivedQueue req;
    req.max_qts = max_qts;
    co_return co_await api().messages().receivedQueue(req);
}

awaitable<bool> TelegramClient::report_encrypted_spam(int32_t chat_id, int64_t access_hash) {
    api::messages_reportEncryptedSpam req;
    req.peer = make_input_encrypted_chat(chat_id, access_hash);
    co_return co_await api().messages().reportEncryptedSpam(req);
}

awaitable<std::shared_ptr<api::Imessages_Stickers>> TelegramClient::get_stickers_by_emoticon(
    const std::string& emoticon, int64_t hash) {
    api::messages_getStickers req;
    req.emoticon = emoticon;
    req.hash = hash;
    co_return co_await api().messages().getStickers(req);
}

awaitable<bool> TelegramClient::reorder_sticker_sets(
    const std::vector<int64_t>& order, bool masks, bool emojis) {
    api::messages_reorderStickerSets req;
    req.masks = masks;
    req.emojis = emojis;
    req.order = order;
    co_return co_await api().messages().reorderStickerSets(req);
}

awaitable<std::shared_ptr<api::IDocument>> TelegramClient::get_document_by_hash(
    const std::vector<uint8_t>& sha256, int64_t size, const std::string& mime_type) {
    api::messages_getDocumentByHash req;
    req.sha256 = sha256;
    req.size = size;
    req.mime_type = mime_type;
    co_return co_await api().messages().getDocumentByHash(req);
}

awaitable<std::shared_ptr<api::Imessages_PeerDialogs>> TelegramClient::get_peer_dialogs(
    const std::vector<std::string>& peers) {
    api::messages_getPeerDialogs req;
    req.peers = co_await resolve_dialog_peers_async(peers);
    co_return co_await api().messages().getPeerDialogs(req);
}

awaitable<bool> TelegramClient::read_featured_stickers(const std::vector<int64_t>& ids) {
    api::messages_readFeaturedStickers req;
    req.id = ids;
    co_return co_await api().messages().readFeaturedStickers(req);
}

awaitable<bool> TelegramClient::save_recent_sticker(
    const std::shared_ptr<api::IDocument>& sticker, bool unsave, bool attached) {
    api::messages_saveRecentSticker req;
    req.attached = attached;
    req.id = make_input_document(sticker, "save_recent_sticker");
    req.unsave = unsave;
    co_return co_await api().messages().saveRecentSticker(req);
}

awaitable<bool> TelegramClient::clear_recent_stickers(bool attached) {
    api::messages_clearRecentStickers req;
    req.attached = attached;
    co_return co_await api().messages().clearRecentStickers(req);
}

awaitable<std::shared_ptr<api::Imessages_ArchivedStickers>> TelegramClient::get_archived_stickers(
    int64_t offset_id, int32_t limit, bool masks, bool emojis) {
    api::messages_getArchivedStickers req;
    req.masks = masks;
    req.emojis = emojis;
    req.offset_id = offset_id;
    req.limit = limit;
    co_return co_await api().messages().getArchivedStickers(req);
}

awaitable<std::shared_ptr<api::Imessages_AllStickers>> TelegramClient::get_mask_stickers(
    int64_t hash) {
    api::messages_getMaskStickers req;
    req.hash = hash;
    co_return co_await api().messages().getMaskStickers(req);
}

awaitable<bool> TelegramClient::set_inline_game_score(
    std::shared_ptr<api::IInputBotInlineMessageID> id,
    const std::string& user_peer,
    int32_t score,
    bool edit_message,
    bool force) {
    api::messages_setInlineGameScore req;
    req.edit_message = edit_message;
    req.force = force;
    req.id = std::move(id);
    req.user_id = co_await resolve_input_user_async(user_peer, "set_inline_game_score");
    req.score = score;
    co_return co_await api().messages().setInlineGameScore(req);
}

awaitable<std::shared_ptr<api::Imessages_HighScores>> TelegramClient::get_inline_game_high_scores(
    std::shared_ptr<api::IInputBotInlineMessageID> id, const std::string& user_peer) {
    api::messages_getInlineGameHighScores req;
    req.id = std::move(id);
    req.user_id = co_await resolve_input_user_async(user_peer, "get_inline_game_high_scores");
    co_return co_await api().messages().getInlineGameHighScores(req);
}

awaitable<bool> TelegramClient::reorder_pinned_dialogs(
    const std::vector<std::string>& order_peers, int32_t folder_id, bool force) {
    api::messages_reorderPinnedDialogs req;
    req.force = force;
    req.folder_id = folder_id;
    req.order = co_await resolve_dialog_peers_async(order_peers);
    co_return co_await api().messages().reorderPinnedDialogs(req);
}

awaitable<std::shared_ptr<api::IMessageMedia>> TelegramClient::upload_media(
    const std::string& peer,
    std::shared_ptr<api::IInputMedia> media,
    const std::optional<std::string>& business_connection_id) {
    api::messages_uploadMedia req;
    req.business_connection_id = business_connection_id;
    req.peer = co_await resolve_peer_async(peer);
    req.media = std::move(media);
    co_return co_await api().messages().uploadMedia(req);
}

awaitable<std::shared_ptr<api::Imessages_Messages>> TelegramClient::get_recent_locations(
    const std::string& peer, int32_t limit, int64_t hash) {
    api::messages_getRecentLocations req;
    req.peer = co_await resolve_peer_async(peer);
    req.limit = limit;
    req.hash = hash;
    co_return co_await api().messages().getRecentLocations(req);
}

awaitable<std::shared_ptr<api::IEncryptedFile>> TelegramClient::upload_encrypted_file(
    int32_t chat_id, int64_t access_hash, std::shared_ptr<api::IInputEncryptedFile> file) {
    api::messages_uploadEncryptedFile req;
    req.peer = make_input_encrypted_chat(chat_id, access_hash);
    req.file = std::move(file);
    co_return co_await api().messages().uploadEncryptedFile(req);
}

awaitable<std::shared_ptr<api::Imessages_FoundStickerSets>> TelegramClient::search_sticker_sets(
    const std::string& query, int64_t hash, bool exclude_featured) {
    api::messages_searchStickerSets req;
    req.exclude_featured = exclude_featured;
    req.q = query;
    req.hash = hash;
    co_return co_await api().messages().searchStickerSets(req);
}

awaitable<std::vector<std::shared_ptr<api::IMessageRange>>> TelegramClient::get_split_ranges() {
    api::messages_getSplitRanges req;
    co_return co_await api().messages().getSplitRanges(req);
}

awaitable<bool> TelegramClient::mark_dialog_unread(
    const std::string& peer, bool unread, const std::optional<std::string>& parent_peer) {
    api::messages_markDialogUnread req;
    req.unread = unread;
    if (parent_peer.has_value() && !parent_peer->empty()) {
        req.parent_peer = co_await resolve_peer_async(*parent_peer);
    }
    req.peer = make_input_dialog_peer(co_await resolve_peer_async(peer));
    co_return co_await api().messages().markDialogUnread(req);
}

awaitable<std::vector<std::shared_ptr<api::IDialogPeer>>> TelegramClient::get_dialog_unread_marks(
    const std::optional<std::string>& parent_peer) {
    api::messages_getDialogUnreadMarks req;
    if (parent_peer.has_value() && !parent_peer->empty()) {
        req.parent_peer = co_await resolve_peer_async(*parent_peer);
    }
    co_return co_await api().messages().getDialogUnreadMarks(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_poll_results(
    const std::string& peer, int32_t msg_id, int64_t poll_hash) {
    api::messages_getPollResults req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.poll_hash = poll_hash;
    co_return co_await api().messages().getPollResults(req);
}

awaitable<std::shared_ptr<api::IEmojiKeywordsDifference>> TelegramClient::get_emoji_keywords(
    const std::string& lang_code) {
    api::messages_getEmojiKeywords req;
    req.lang_code = lang_code;
    co_return co_await api().messages().getEmojiKeywords(req);
}

awaitable<std::shared_ptr<api::IEmojiKeywordsDifference>>
TelegramClient::get_emoji_keywords_difference(const std::string& lang_code, int32_t from_version) {
    api::messages_getEmojiKeywordsDifference req;
    req.lang_code = lang_code;
    req.from_version = from_version;
    co_return co_await api().messages().getEmojiKeywordsDifference(req);
}

awaitable<std::vector<std::shared_ptr<api::IEmojiLanguage>>>
TelegramClient::get_emoji_keywords_languages(const std::vector<std::string>& lang_codes) {
    api::messages_getEmojiKeywordsLanguages req;
    req.lang_codes = lang_codes;
    co_return co_await api().messages().getEmojiKeywordsLanguages(req);
}

awaitable<std::shared_ptr<api::IEmojiURL>> TelegramClient::get_emoji_url(
    const std::string& lang_code) {
    api::messages_getEmojiURL req;
    req.lang_code = lang_code;
    co_return co_await api().messages().getEmojiURL(req);
}

awaitable<std::vector<std::shared_ptr<api::Imessages_SearchCounter>>>
TelegramClient::get_search_counters(
    const std::string& peer,
    const std::vector<std::shared_ptr<api::IMessagesFilter>>& filters,
    const std::optional<std::string>& saved_peer,
    std::optional<int32_t> top_msg_id) {
    api::messages_getSearchCounters req;
    req.peer = co_await resolve_peer_async(peer);
    if (saved_peer.has_value() && !saved_peer->empty()) {
        req.saved_peer_id = co_await resolve_peer_async(*saved_peer);
    }
    req.top_msg_id = top_msg_id;
    req.filters = filters;
    co_return co_await api().messages().getSearchCounters(req);
}

awaitable<std::shared_ptr<api::IUrlAuthResult>> TelegramClient::request_url_auth(
    const std::optional<std::string>& peer,
    std::optional<int32_t> msg_id,
    std::optional<int32_t> button_id,
    const std::optional<std::string>& url,
    const std::optional<std::string>& in_app_origin) {
    api::messages_requestUrlAuth req;
    if (peer.has_value() && !peer->empty()) {
        req.peer = co_await resolve_peer_async(*peer);
    }
    req.msg_id = msg_id;
    req.button_id = button_id;
    req.url = url;
    req.in_app_origin = in_app_origin;
    co_return co_await api().messages().requestUrlAuth(req);
}

awaitable<std::shared_ptr<api::IUrlAuthResult>> TelegramClient::accept_url_auth(
    bool write_allowed,
    bool share_phone_number,
    const std::optional<std::string>& peer,
    std::optional<int32_t> msg_id,
    std::optional<int32_t> button_id,
    const std::optional<std::string>& url,
    const std::optional<std::string>& match_code,
    std::shared_ptr<api::IInputTonConnectOauthSession> tonconnect_session) {
    api::messages_acceptUrlAuth req;
    req.write_allowed = write_allowed;
    req.share_phone_number = share_phone_number;
    if (peer.has_value() && !peer->empty()) {
        req.peer = co_await resolve_peer_async(*peer);
    }
    req.msg_id = msg_id;
    req.button_id = button_id;
    req.url = url;
    req.match_code = match_code;
    if (tonconnect_session) {
        req.tonconnect_session = std::move(tonconnect_session);
    }
    co_return co_await api().messages().acceptUrlAuth(req);
}

awaitable<bool> TelegramClient::toggle_sticker_sets(
    const std::vector<std::string>& short_names, bool uninstall, bool archive, bool unarchive) {
    api::messages_toggleStickerSets req;
    req.uninstall = uninstall;
    req.archive = archive;
    req.unarchive = unarchive;
    req.stickersets.reserve(short_names.size());
    for (const auto& sn : short_names) {
        req.stickersets.push_back(make_input_sticker_set(sn));
    }
    co_return co_await api().messages().toggleStickerSets(req);
}

awaitable<std::vector<std::shared_ptr<api::IDialogFilterSuggested>>>
TelegramClient::get_suggested_dialog_filters() {
    api::messages_getSuggestedDialogFilters req;
    co_return co_await api().messages().getSuggestedDialogFilters(req);
}

awaitable<std::shared_ptr<api::Imessages_FeaturedStickers>>
TelegramClient::get_old_featured_stickers(int32_t offset, int32_t limit, int64_t hash) {
    api::messages_getOldFeaturedStickers req;
    req.offset = offset;
    req.limit = limit;
    req.hash = hash;
    co_return co_await api().messages().getOldFeaturedStickers(req);
}

awaitable<bool> TelegramClient::read_discussion(
    const std::string& peer, int32_t msg_id, int32_t read_max_id) {
    api::messages_readDiscussion req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.read_max_id = read_max_id;
    co_return co_await api().messages().readDiscussion(req);
}

awaitable<std::shared_ptr<api::Imessages_AffectedFoundMessages>>
TelegramClient::delete_phone_call_history(bool revoke) {
    api::messages_deletePhoneCallHistory req;
    req.revoke = revoke;
    co_return co_await api().messages().deletePhoneCallHistory(req);
}

awaitable<std::shared_ptr<api::Imessages_HistoryImportParsed>>
TelegramClient::check_history_import(const std::string& import_head) {
    api::messages_checkHistoryImport req;
    req.import_head = import_head;
    co_return co_await api().messages().checkHistoryImport(req);
}

awaitable<std::shared_ptr<api::Imessages_HistoryImport>> TelegramClient::init_history_import(
    const std::string& peer, const std::string& file_path, int32_t media_count) {
    api::messages_initHistoryImport req;
    req.peer = co_await resolve_peer_async(peer);
    req.file = co_await upload_file(file_path);
    req.media_count = media_count;
    co_return co_await api().messages().initHistoryImport(req);
}

awaitable<std::shared_ptr<api::IMessageMedia>> TelegramClient::upload_imported_media(
    const std::string& peer,
    int64_t import_id,
    const std::string& file_name,
    std::shared_ptr<api::IInputMedia> media) {
    api::messages_uploadImportedMedia req;
    req.peer = co_await resolve_peer_async(peer);
    req.import_id = import_id;
    req.file_name = file_name;
    req.media = std::move(media);
    co_return co_await api().messages().uploadImportedMedia(req);
}

awaitable<bool> TelegramClient::start_history_import(const std::string& peer, int64_t import_id) {
    api::messages_startHistoryImport req;
    req.peer = co_await resolve_peer_async(peer);
    req.import_id = import_id;
    co_return co_await api().messages().startHistoryImport(req);
}

awaitable<bool> TelegramClient::delete_revoked_exported_chat_invites(
    const std::string& peer, const std::string& admin_peer) {
    api::messages_deleteRevokedExportedChatInvites req;
    req.peer = co_await resolve_peer_async(peer);
    req.admin_id = co_await resolve_input_user_async(
        admin_peer, "delete_revoked_exported_chat_invites");
    co_return co_await api().messages().deleteRevokedExportedChatInvites(req);
}

awaitable<bool> TelegramClient::delete_exported_chat_invite(
    const std::string& peer, const std::string& link) {
    api::messages_deleteExportedChatInvite req;
    req.peer = co_await resolve_peer_async(peer);
    req.link = link;
    co_return co_await api().messages().deleteExportedChatInvite(req);
}

awaitable<std::shared_ptr<api::Imessages_ChatAdminsWithInvites>>
TelegramClient::get_admins_with_invites(const std::string& peer) {
    api::messages_getAdminsWithInvites req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().messages().getAdminsWithInvites(req);
}

awaitable<std::shared_ptr<api::Imessages_CheckedHistoryImportPeer>>
TelegramClient::check_history_import_peer(const std::string& peer) {
    api::messages_checkHistoryImportPeer req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().messages().checkHistoryImportPeer(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_chat_theme(
    const std::string& peer, std::shared_ptr<api::IInputChatTheme> theme) {
    api::messages_setChatTheme req;
    req.peer = co_await resolve_peer_async(peer);
    req.theme = std::move(theme);
    co_return co_await api().messages().setChatTheme(req);
}

awaitable<std::shared_ptr<api::Imessages_SearchResultsCalendar>>
TelegramClient::get_search_results_calendar(
    const std::string& peer,
    std::shared_ptr<api::IMessagesFilter> filter,
    int32_t offset_id,
    int32_t offset_date,
    const std::optional<std::string>& saved_peer) {
    api::messages_getSearchResultsCalendar req;
    req.peer = co_await resolve_peer_async(peer);
    if (saved_peer.has_value() && !saved_peer->empty()) {
        req.saved_peer_id = co_await resolve_peer_async(*saved_peer);
    }
    req.filter = std::move(filter);
    req.offset_id = offset_id;
    req.offset_date = offset_date;
    co_return co_await api().messages().getSearchResultsCalendar(req);
}

awaitable<std::shared_ptr<api::Imessages_SearchResultsPositions>>
TelegramClient::get_search_results_positions(
    const std::string& peer,
    std::shared_ptr<api::IMessagesFilter> filter,
    int32_t offset_id,
    int32_t limit,
    const std::optional<std::string>& saved_peer) {
    api::messages_getSearchResultsPositions req;
    req.peer = co_await resolve_peer_async(peer);
    if (saved_peer.has_value() && !saved_peer->empty()) {
        req.saved_peer_id = co_await resolve_peer_async(*saved_peer);
    }
    req.filter = std::move(filter);
    req.offset_id = offset_id;
    req.limit = limit;
    co_return co_await api().messages().getSearchResultsPositions(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::hide_all_chat_join_requests(
    const std::string& peer, bool approved, const std::optional<std::string>& link) {
    api::messages_hideAllChatJoinRequests req;
    req.approved = approved;
    req.peer = co_await resolve_peer_async(peer);
    req.link = link;
    co_return co_await api().messages().hideAllChatJoinRequests(req);
}

awaitable<bool> TelegramClient::save_default_send_as(
    const std::string& peer, const std::string& send_as_peer) {
    api::messages_saveDefaultSendAs req;
    req.peer = co_await resolve_peer_async(peer);
    req.send_as = co_await resolve_peer_async(send_as_peer);
    co_return co_await api().messages().saveDefaultSendAs(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_messages_reactions(
    const std::string& peer, const std::vector<int32_t>& msg_ids) {
    api::messages_getMessagesReactions req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_ids;
    co_return co_await api().messages().getMessagesReactions(req);
}

awaitable<std::shared_ptr<api::Imessages_Messages>> TelegramClient::get_unread_reactions(
    const std::string& peer,
    int32_t offset_id,
    int32_t add_offset,
    int32_t limit,
    int32_t max_id,
    int32_t min_id,
    std::optional<int32_t> top_msg_id,
    const std::optional<std::string>& saved_peer) {
    api::messages_getUnreadReactions req;
    req.peer = co_await resolve_peer_async(peer);
    req.top_msg_id = top_msg_id;
    if (saved_peer.has_value() && !saved_peer->empty()) {
        req.saved_peer_id = co_await resolve_peer_async(*saved_peer);
    }
    req.offset_id = offset_id;
    req.add_offset = add_offset;
    req.limit = limit;
    req.max_id = max_id;
    req.min_id = min_id;
    co_return co_await api().messages().getUnreadReactions(req);
}

awaitable<std::shared_ptr<api::Imessages_Messages>> TelegramClient::search_sent_media(
    const std::string& query, std::shared_ptr<api::IMessagesFilter> filter, int32_t limit) {
    api::messages_searchSentMedia req;
    req.q = query;
    req.filter = std::move(filter);
    req.limit = limit;
    co_return co_await api().messages().searchSentMedia(req);
}

awaitable<std::shared_ptr<api::IAttachMenuBots>> TelegramClient::get_attach_menu_bots(
    int64_t hash) {
    api::messages_getAttachMenuBots req;
    req.hash = hash;
    co_return co_await api().messages().getAttachMenuBots(req);
}

awaitable<std::shared_ptr<api::IAttachMenuBotsBot>> TelegramClient::get_attach_menu_bot(
    const std::string& bot_peer) {
    api::messages_getAttachMenuBot req;
    req.bot = co_await resolve_input_user_async(bot_peer, "get_attach_menu_bot");
    co_return co_await api().messages().getAttachMenuBot(req);
}

awaitable<bool> TelegramClient::toggle_bot_in_attach_menu(
    const std::string& bot_peer, bool enabled, bool write_allowed) {
    api::messages_toggleBotInAttachMenu req;
    req.write_allowed = write_allowed;
    req.bot = co_await resolve_input_user_async(bot_peer, "toggle_bot_in_attach_menu");
    req.enabled = enabled;
    co_return co_await api().messages().toggleBotInAttachMenu(req);
}

awaitable<std::shared_ptr<api::IWebViewResult>> TelegramClient::request_web_view(
    const std::string& peer,
    const std::string& bot_peer,
    const std::string& platform,
    const std::optional<std::string>& url,
    const std::optional<std::string>& start_param,
    const std::optional<std::string>& theme_params_json,
    bool from_bot_menu,
    bool silent,
    bool compact,
    bool fullscreen,
    std::shared_ptr<api::IInputReplyTo> reply_to,
    const std::optional<std::string>& send_as_peer) {
    api::messages_requestWebView req;
    req.from_bot_menu = from_bot_menu;
    req.silent = silent;
    req.compact = compact;
    req.fullscreen = fullscreen;
    req.peer = co_await resolve_peer_async(peer);
    req.bot = co_await resolve_input_user_async(bot_peer, "request_web_view");
    req.url = url;
    req.start_param = start_param;
    if (theme_params_json.has_value()) req.theme_params = make_data_json(*theme_params_json);
    req.platform = platform;
    if (reply_to) req.reply_to = std::move(reply_to);
    if (send_as_peer.has_value() && !send_as_peer->empty()) {
        req.send_as = co_await resolve_peer_async(*send_as_peer);
    }
    co_return co_await api().messages().requestWebView(req);
}

awaitable<bool> TelegramClient::prolong_web_view(
    const std::string& peer,
    const std::string& bot_peer,
    int64_t query_id,
    bool silent,
    std::shared_ptr<api::IInputReplyTo> reply_to,
    const std::optional<std::string>& send_as_peer) {
    api::messages_prolongWebView req;
    req.silent = silent;
    req.peer = co_await resolve_peer_async(peer);
    req.bot = co_await resolve_input_user_async(bot_peer, "prolong_web_view");
    req.query_id = query_id;
    if (reply_to) req.reply_to = std::move(reply_to);
    if (send_as_peer.has_value() && !send_as_peer->empty()) {
        req.send_as = co_await resolve_peer_async(*send_as_peer);
    }
    co_return co_await api().messages().prolongWebView(req);
}

awaitable<std::shared_ptr<api::IWebViewResult>> TelegramClient::request_simple_web_view(
    const std::string& bot_peer,
    const std::string& platform,
    const std::optional<std::string>& url,
    const std::optional<std::string>& start_param,
    const std::optional<std::string>& theme_params_json,
    bool from_switch_webview,
    bool from_side_menu,
    bool compact,
    bool fullscreen) {
    api::messages_requestSimpleWebView req;
    req.from_switch_webview = from_switch_webview;
    req.from_side_menu = from_side_menu;
    req.compact = compact;
    req.fullscreen = fullscreen;
    req.bot = co_await resolve_input_user_async(bot_peer, "request_simple_web_view");
    req.url = url;
    req.start_param = start_param;
    if (theme_params_json.has_value()) req.theme_params = make_data_json(*theme_params_json);
    req.platform = platform;
    co_return co_await api().messages().requestSimpleWebView(req);
}

awaitable<std::shared_ptr<api::IWebViewMessageSent>> TelegramClient::send_web_view_result_message(
    const std::string& bot_query_id, std::shared_ptr<api::IInputBotInlineResult> result) {
    api::messages_sendWebViewResultMessage req;
    req.bot_query_id = bot_query_id;
    req.result = std::move(result);
    co_return co_await api().messages().sendWebViewResultMessage(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_web_view_data(
    const std::string& bot_peer, const std::string& button_text, const std::string& data) {
    api::messages_sendWebViewData req;
    req.bot = co_await resolve_input_user_async(bot_peer, "send_web_view_data");
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.button_text = button_text;
    req.data = data;
    co_return co_await api().messages().sendWebViewData(req);
}

awaitable<std::shared_ptr<api::Imessages_FeaturedStickers>>
TelegramClient::get_featured_emoji_stickers(int64_t hash) {
    api::messages_getFeaturedEmojiStickers req;
    req.hash = hash;
    co_return co_await api().messages().getFeaturedEmojiStickers(req);
}

awaitable<bool> TelegramClient::report_reaction(
    const std::string& peer, int32_t msg_id, const std::string& reaction_peer) {
    api::messages_reportReaction req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.reaction_peer = co_await resolve_peer_async(reaction_peer);
    co_return co_await api().messages().reportReaction(req);
}

awaitable<std::shared_ptr<api::Imessages_Reactions>> TelegramClient::get_top_reactions(
    int32_t limit, int64_t hash) {
    api::messages_getTopReactions req;
    req.limit = limit;
    req.hash = hash;
    co_return co_await api().messages().getTopReactions(req);
}

awaitable<std::shared_ptr<api::Imessages_Reactions>> TelegramClient::get_recent_reactions(
    int32_t limit, int64_t hash) {
    api::messages_getRecentReactions req;
    req.limit = limit;
    req.hash = hash;
    co_return co_await api().messages().getRecentReactions(req);
}

awaitable<bool> TelegramClient::clear_recent_reactions() {
    api::messages_clearRecentReactions req;
    co_return co_await api().messages().clearRecentReactions(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_extended_media(
    const std::string& peer, const std::vector<int32_t>& msg_ids) {
    api::messages_getExtendedMedia req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_ids;
    co_return co_await api().messages().getExtendedMedia(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_bot_requested_peer(
    const std::string& peer,
    int32_t button_id,
    const std::vector<std::string>& requested_peers,
    std::optional<int32_t> msg_id,
    const std::optional<std::string>& webapp_req_id) {
    api::messages_sendBotRequestedPeer req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.webapp_req_id = webapp_req_id;
    req.button_id = button_id;
    req.requested_peers = co_await resolve_peers_async(requested_peers);
    co_return co_await api().messages().sendBotRequestedPeer(req);
}

awaitable<std::shared_ptr<api::Imessages_EmojiGroups>> TelegramClient::get_emoji_groups(
    int32_t hash) {
    api::messages_getEmojiGroups req;
    req.hash = hash;
    co_return co_await api().messages().getEmojiGroups(req);
}

awaitable<std::shared_ptr<api::Imessages_EmojiGroups>> TelegramClient::get_emoji_status_groups(
    int32_t hash) {
    api::messages_getEmojiStatusGroups req;
    req.hash = hash;
    co_return co_await api().messages().getEmojiStatusGroups(req);
}

awaitable<std::shared_ptr<api::Imessages_EmojiGroups>>
TelegramClient::get_emoji_profile_photo_groups(int32_t hash) {
    api::messages_getEmojiProfilePhotoGroups req;
    req.hash = hash;
    co_return co_await api().messages().getEmojiProfilePhotoGroups(req);
}

awaitable<std::shared_ptr<api::Imessages_BotApp>> TelegramClient::get_bot_app(
    std::shared_ptr<api::IInputBotApp> app, int64_t hash) {
    api::messages_getBotApp req;
    req.app = std::move(app);
    req.hash = hash;
    co_return co_await api().messages().getBotApp(req);
}

awaitable<std::shared_ptr<api::IWebViewResult>> TelegramClient::request_app_web_view(
    const std::string& peer,
    std::shared_ptr<api::IInputBotApp> app,
    const std::string& platform,
    const std::optional<std::string>& start_param,
    const std::optional<std::string>& theme_params_json,
    bool write_allowed,
    bool compact,
    bool fullscreen) {
    api::messages_requestAppWebView req;
    req.write_allowed = write_allowed;
    req.compact = compact;
    req.fullscreen = fullscreen;
    req.peer = co_await resolve_peer_async(peer);
    req.app = std::move(app);
    req.start_param = start_param;
    if (theme_params_json.has_value()) req.theme_params = make_data_json(*theme_params_json);
    req.platform = platform;
    co_return co_await api().messages().requestAppWebView(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_chat_wall_paper(
    const std::string& peer,
    std::shared_ptr<api::IInputWallPaper> wallpaper,
    std::shared_ptr<api::IWallPaperSettings> settings,
    std::optional<int32_t> msg_id,
    bool for_both,
    bool revert) {
    api::messages_setChatWallPaper req;
    req.for_both = for_both;
    req.revert = revert;
    req.peer = co_await resolve_peer_async(peer);
    if (wallpaper) req.wallpaper = std::move(wallpaper);
    if (settings) req.settings = std::move(settings);
    req.id = msg_id;
    co_return co_await api().messages().setChatWallPaper(req);
}

awaitable<std::shared_ptr<api::Imessages_FoundStickerSets>>
TelegramClient::search_emoji_sticker_sets(
    const std::string& query, int64_t hash, bool exclude_featured) {
    api::messages_searchEmojiStickerSets req;
    req.exclude_featured = exclude_featured;
    req.q = query;
    req.hash = hash;
    co_return co_await api().messages().searchEmojiStickerSets(req);
}

awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> TelegramClient::delete_saved_history(
    const std::string& peer,
    int32_t max_id,
    const std::optional<std::string>& parent_peer,
    std::optional<int32_t> min_date,
    std::optional<int32_t> max_date) {
    api::messages_deleteSavedHistory req;
    if (parent_peer.has_value() && !parent_peer->empty()) {
        req.parent_peer = co_await resolve_peer_async(*parent_peer);
    }
    req.peer = co_await resolve_peer_async(peer);
    req.max_id = max_id;
    req.min_date = min_date;
    req.max_date = max_date;
    co_return co_await api().messages().deleteSavedHistory(req);
}

awaitable<std::shared_ptr<api::Imessages_SavedDialogs>>
TelegramClient::get_pinned_saved_dialogs() {
    api::messages_getPinnedSavedDialogs req;
    co_return co_await api().messages().getPinnedSavedDialogs(req);
}

awaitable<bool> TelegramClient::toggle_saved_dialog_pin(const std::string& peer, bool pinned) {
    api::messages_toggleSavedDialogPin req;
    req.pinned = pinned;
    req.peer = make_input_dialog_peer(co_await resolve_peer_async(peer));
    co_return co_await api().messages().toggleSavedDialogPin(req);
}

awaitable<bool> TelegramClient::reorder_pinned_saved_dialogs(
    const std::vector<std::string>& order_peers, bool force) {
    api::messages_reorderPinnedSavedDialogs req;
    req.force = force;
    req.order = co_await resolve_dialog_peers_async(order_peers);
    co_return co_await api().messages().reorderPinnedSavedDialogs(req);
}

awaitable<std::shared_ptr<api::Imessages_SavedReactionTags>>
TelegramClient::get_saved_reaction_tags(const std::optional<std::string>& peer, int64_t hash) {
    api::messages_getSavedReactionTags req;
    if (peer.has_value() && !peer->empty()) {
        req.peer = co_await resolve_peer_async(*peer);
    }
    req.hash = hash;
    co_return co_await api().messages().getSavedReactionTags(req);
}

awaitable<bool> TelegramClient::update_saved_reaction_tag(
    std::shared_ptr<api::IReaction> reaction, const std::optional<std::string>& title) {
    api::messages_updateSavedReactionTag req;
    req.reaction = std::move(reaction);
    req.title = title;
    co_return co_await api().messages().updateSavedReactionTag(req);
}

awaitable<std::shared_ptr<api::Imessages_Reactions>> TelegramClient::get_default_tag_reactions(
    int64_t hash) {
    api::messages_getDefaultTagReactions req;
    req.hash = hash;
    co_return co_await api().messages().getDefaultTagReactions(req);
}

awaitable<bool> TelegramClient::reorder_quick_replies(const std::vector<int32_t>& order) {
    api::messages_reorderQuickReplies req;
    req.order = order;
    co_return co_await api().messages().reorderQuickReplies(req);
}

awaitable<std::shared_ptr<api::Imessages_Messages>> TelegramClient::get_quick_reply_messages(
    int32_t shortcut_id, const std::optional<std::vector<int32_t>>& msg_ids, int64_t hash) {
    api::messages_getQuickReplyMessages req;
    req.shortcut_id = shortcut_id;
    req.id = msg_ids;
    req.hash = hash;
    co_return co_await api().messages().getQuickReplyMessages(req);
}

awaitable<bool> TelegramClient::toggle_dialog_filter_tags(bool enabled) {
    api::messages_toggleDialogFilterTags req;
    req.enabled = enabled;
    co_return co_await api().messages().toggleDialogFilterTags(req);
}

awaitable<std::shared_ptr<api::Imessages_MyStickers>> TelegramClient::get_my_stickers(
    int64_t offset_id, int32_t limit) {
    api::messages_getMyStickers req;
    req.offset_id = offset_id;
    req.limit = limit;
    co_return co_await api().messages().getMyStickers(req);
}

awaitable<std::shared_ptr<api::Imessages_EmojiGroups>> TelegramClient::get_emoji_sticker_groups(
    int32_t hash) {
    api::messages_getEmojiStickerGroups req;
    req.hash = hash;
    co_return co_await api().messages().getEmojiStickerGroups(req);
}

awaitable<std::vector<std::shared_ptr<api::IFactCheck>>> TelegramClient::get_fact_check(
    const std::string& peer, const std::vector<int32_t>& msg_ids) {
    api::messages_getFactCheck req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_ids;
    co_return co_await api().messages().getFactCheck(req);
}

awaitable<std::shared_ptr<api::IWebViewResult>> TelegramClient::request_main_web_view(
    const std::string& peer,
    const std::string& bot_peer,
    const std::string& platform,
    const std::optional<std::string>& start_param,
    const std::optional<std::string>& theme_params_json,
    bool compact,
    bool fullscreen) {
    api::messages_requestMainWebView req;
    req.compact = compact;
    req.fullscreen = fullscreen;
    req.peer = co_await resolve_peer_async(peer);
    req.bot = co_await resolve_input_user_async(bot_peer, "request_main_web_view");
    req.start_param = start_param;
    if (theme_params_json.has_value()) req.theme_params = make_data_json(*theme_params_json);
    req.platform = platform;
    co_return co_await api().messages().requestMainWebView(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_paid_reaction(
    const std::string& peer,
    int32_t msg_id,
    int32_t count,
    std::shared_ptr<api::IPaidReactionPrivacy> privacy) {
    api::messages_sendPaidReaction req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.count = count;
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    if (privacy) req.private_ = std::move(privacy);
    co_return co_await api().messages().sendPaidReaction(req);
}

awaitable<bool> TelegramClient::toggle_paid_reaction_privacy(
    const std::string& peer, int32_t msg_id, std::shared_ptr<api::IPaidReactionPrivacy> privacy) {
    api::messages_togglePaidReactionPrivacy req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.private_ = std::move(privacy);
    co_return co_await api().messages().togglePaidReactionPrivacy(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_paid_reaction_privacy() {
    api::messages_getPaidReactionPrivacy req;
    co_return co_await api().messages().getPaidReactionPrivacy(req);
}

awaitable<bool> TelegramClient::view_sponsored_message(const std::vector<uint8_t>& random_id) {
    api::messages_viewSponsoredMessage req;
    req.random_id = random_id;
    co_return co_await api().messages().viewSponsoredMessage(req);
}

awaitable<bool> TelegramClient::click_sponsored_message(
    const std::vector<uint8_t>& random_id, bool media, bool fullscreen) {
    api::messages_clickSponsoredMessage req;
    req.media = media;
    req.fullscreen = fullscreen;
    req.random_id = random_id;
    co_return co_await api().messages().clickSponsoredMessage(req);
}

awaitable<std::shared_ptr<api::Ichannels_SponsoredMessageReportResult>>
TelegramClient::report_sponsored_message(
    const std::vector<uint8_t>& random_id, const std::vector<uint8_t>& option) {
    api::messages_reportSponsoredMessage req;
    req.random_id = random_id;
    req.option = option;
    co_return co_await api().messages().reportSponsoredMessage(req);
}

awaitable<std::shared_ptr<api::Imessages_SponsoredMessages>>
TelegramClient::get_sponsored_messages(const std::string& peer, std::optional<int32_t> msg_id) {
    api::messages_getSponsoredMessages req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    co_return co_await api().messages().getSponsoredMessages(req);
}

awaitable<std::shared_ptr<api::Imessages_BotPreparedInlineMessage>>
TelegramClient::save_prepared_inline_message(
    std::shared_ptr<api::IInputBotInlineResult> result,
    const std::string& user_peer,
    const std::optional<std::vector<std::shared_ptr<api::IInlineQueryPeerType>>>& peer_types) {
    api::messages_savePreparedInlineMessage req;
    req.result = std::move(result);
    req.user_id = co_await resolve_input_user_async(user_peer, "save_prepared_inline_message");
    req.peer_types = peer_types;
    co_return co_await api().messages().savePreparedInlineMessage(req);
}

awaitable<std::shared_ptr<api::Imessages_PreparedInlineMessage>>
TelegramClient::get_prepared_inline_message(const std::string& bot_peer, const std::string& id) {
    api::messages_getPreparedInlineMessage req;
    req.bot = co_await resolve_input_user_async(bot_peer, "get_prepared_inline_message");
    req.id = id;
    co_return co_await api().messages().getPreparedInlineMessage(req);
}

awaitable<std::shared_ptr<api::Imessages_FoundStickers>> TelegramClient::search_stickers(
    const std::string& query,
    const std::string& emoticon,
    const std::vector<std::string>& lang_code,
    int32_t offset,
    int32_t limit,
    int64_t hash,
    bool emojis) {
    api::messages_searchStickers req;
    req.emojis = emojis;
    req.q = query;
    req.emoticon = emoticon;
    req.lang_code = lang_code;
    req.offset = offset;
    req.limit = limit;
    req.hash = hash;
    co_return co_await api().messages().searchStickers(req);
}

awaitable<bool> TelegramClient::report_messages_delivery(
    const std::string& peer, const std::vector<int32_t>& msg_ids, bool push) {
    api::messages_reportMessagesDelivery req;
    req.push = push;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_ids;
    co_return co_await api().messages().reportMessagesDelivery(req);
}

awaitable<std::shared_ptr<api::Imessages_SavedDialogs>> TelegramClient::get_saved_dialogs_by_id(
    const std::vector<std::string>& peers, const std::optional<std::string>& parent_peer) {
    api::messages_getSavedDialogsByID req;
    if (parent_peer.has_value() && !parent_peer->empty()) {
        req.parent_peer = co_await resolve_peer_async(*parent_peer);
    }
    req.ids = co_await resolve_peers_async(peers);
    co_return co_await api().messages().getSavedDialogsByID(req);
}

awaitable<bool> TelegramClient::read_saved_history(
    const std::string& parent_peer, const std::string& peer, int32_t max_id) {
    api::messages_readSavedHistory req;
    req.parent_peer = co_await resolve_peer_async(parent_peer);
    req.peer = co_await resolve_peer_async(peer);
    req.max_id = max_id;
    co_return co_await api().messages().readSavedHistory(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_todo_completed(
    const std::string& peer,
    int32_t msg_id,
    const std::vector<int32_t>& completed,
    const std::vector<int32_t>& incompleted) {
    api::messages_toggleTodoCompleted req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.completed = completed;
    req.incompleted = incompleted;
    co_return co_await api().messages().toggleTodoCompleted(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::append_todo_list(
    const std::string& peer,
    int32_t msg_id,
    const std::vector<std::shared_ptr<api::ITodoItem>>& list) {
    api::messages_appendTodoList req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.list = list;
    co_return co_await api().messages().appendTodoList(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_suggested_post_approval(
    const std::string& peer,
    int32_t msg_id,
    bool reject,
    std::optional<int32_t> schedule_date,
    const std::optional<std::string>& reject_comment) {
    api::messages_toggleSuggestedPostApproval req;
    req.reject = reject;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.schedule_date = schedule_date;
    req.reject_comment = reject_comment;
    co_return co_await api().messages().toggleSuggestedPostApproval(req);
}

awaitable<std::shared_ptr<api::Imessages_ForumTopics>> TelegramClient::get_forum_topics_by_id(
    const std::string& peer, const std::vector<int32_t>& topic_ids) {
    api::messages_getForumTopicsByID req;
    req.peer = co_await resolve_peer_async(peer);
    req.topics = topic_ids;
    co_return co_await api().messages().getForumTopicsByID(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::reorder_pinned_forum_topics(
    const std::string& peer, const std::vector<int32_t>& order, bool force) {
    api::messages_reorderPinnedForumTopics req;
    req.force = force;
    req.peer = co_await resolve_peer_async(peer);
    req.order = order;
    co_return co_await api().messages().reorderPinnedForumTopics(req);
}

awaitable<std::shared_ptr<api::Imessages_EmojiGameInfo>> TelegramClient::get_emoji_game_info() {
    api::messages_getEmojiGameInfo req;
    co_return co_await api().messages().getEmojiGameInfo(req);
}

awaitable<std::shared_ptr<api::ITextWithEntities>> TelegramClient::summarize_text(
    const std::string& peer,
    int32_t msg_id,
    const std::optional<std::string>& to_lang,
    const std::optional<std::string>& tone) {
    api::messages_summarizeText req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    req.to_lang = to_lang;
    req.tone = tone;
    co_return co_await api().messages().summarizeText(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_chat_creator(
    const std::string& peer, const std::string& user_peer, const std::string& password) {
    api::messages_editChatCreator req;
    req.peer = co_await resolve_peer_async(peer);
    req.user_id = co_await resolve_input_user_async(user_peer, "edit_chat_creator");
    req.password = co_await build_srp_password_async(password);
    co_return co_await api().messages().editChatCreator(req);
}

awaitable<std::shared_ptr<api::IUser>> TelegramClient::get_future_chat_creator_after_leave(
    const std::string& peer) {
    api::messages_getFutureChatCreatorAfterLeave req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().messages().getFutureChatCreatorAfterLeave(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_chat_participant_rank(
    const std::string& peer, const std::string& participant_peer, const std::string& rank) {
    api::messages_editChatParticipantRank req;
    req.peer = co_await resolve_peer_async(peer);
    req.participant = co_await resolve_peer_async(participant_peer);
    req.rank = rank;
    co_return co_await api().messages().editChatParticipantRank(req);
}

awaitable<bool> TelegramClient::decline_url_auth(const std::string& url) {
    api::messages_declineUrlAuth req;
    req.url = url;
    co_return co_await api().messages().declineUrlAuth(req);
}

awaitable<bool> TelegramClient::check_url_auth_match_code(
    const std::string& url, const std::string& match_code) {
    api::messages_checkUrlAuthMatchCode req;
    req.url = url;
    req.match_code = match_code;
    co_return co_await api().messages().checkUrlAuthMatchCode(req);
}

awaitable<std::shared_ptr<api::Imessages_ComposedMessageWithAI>>
TelegramClient::compose_message_with_ai(
    const std::string& html_text,
    bool proofread,
    bool emojify,
    const std::optional<std::string>& translate_to_lang,
    std::shared_ptr<api::IInputAiComposeTone> tone) {
    api::messages_composeMessageWithAI req;
    req.proofread = proofread;
    req.emojify = emojify;
    req.text = make_text_with_entities_from_html(html_text);
    req.translate_to_lang = translate_to_lang;
    if (tone) req.tone = std::move(tone);
    co_return co_await api().messages().composeMessageWithAI(req);
}

awaitable<bool> TelegramClient::report_read_metrics(
    const std::string& peer,
    const std::vector<std::shared_ptr<api::IInputMessageReadMetric>>& metrics) {
    api::messages_reportReadMetrics req;
    req.peer = co_await resolve_peer_async(peer);
    req.metrics = metrics;
    co_return co_await api().messages().reportReadMetrics(req);
}

awaitable<bool> TelegramClient::report_music_listen(
    const std::shared_ptr<api::IDocument>& doc, int32_t listened_duration) {
    api::messages_reportMusicListen req;
    req.id = make_input_document(doc, "report_music_listen");
    req.listened_duration = listened_duration;
    co_return co_await api().messages().reportMusicListen(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::add_poll_answer(
    const std::string& peer, int32_t msg_id, std::shared_ptr<api::IPollAnswer> answer) {
    api::messages_addPollAnswer req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.answer = std::move(answer);
    co_return co_await api().messages().addPollAnswer(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::delete_poll_answer(
    const std::string& peer, int32_t msg_id, const std::vector<uint8_t>& option) {
    api::messages_deletePollAnswer req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.option = option;
    co_return co_await api().messages().deletePollAnswer(req);
}

awaitable<std::shared_ptr<api::Imessages_Messages>> TelegramClient::get_unread_poll_votes(
    const std::string& peer,
    int32_t offset_id,
    int32_t add_offset,
    int32_t limit,
    int32_t max_id,
    int32_t min_id,
    std::optional<int32_t> top_msg_id) {
    api::messages_getUnreadPollVotes req;
    req.peer = co_await resolve_peer_async(peer);
    req.top_msg_id = top_msg_id;
    req.offset_id = offset_id;
    req.add_offset = add_offset;
    req.limit = limit;
    req.max_id = max_id;
    req.min_id = min_id;
    co_return co_await api().messages().getUnreadPollVotes(req);
}

awaitable<std::shared_ptr<api::Imessages_AffectedHistory>> TelegramClient::read_poll_votes(
    const std::string& peer, std::optional<int32_t> top_msg_id) {
    api::messages_readPollVotes req;
    req.peer = co_await resolve_peer_async(peer);
    req.top_msg_id = top_msg_id;
    co_return co_await api().messages().readPollVotes(req);
}

awaitable<std::shared_ptr<api::IInputBotInlineMessageID>>
TelegramClient::set_bot_guest_chat_result(
    int64_t query_id, std::shared_ptr<api::IInputBotInlineResult> result) {
    api::messages_setBotGuestChatResult req;
    req.query_id = query_id;
    req.result = std::move(result);
    co_return co_await api().messages().setBotGuestChatResult(req);
}

awaitable<bool> TelegramClient::delete_participant_reactions(
    const std::string& peer, const std::string& participant_peer) {
    api::messages_deleteParticipantReactions req;
    req.peer = co_await resolve_peer_async(peer);
    req.participant = co_await resolve_peer_async(participant_peer);
    co_return co_await api().messages().deleteParticipantReactions(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::delete_participant_reaction(
    const std::string& peer, int32_t msg_id, const std::string& participant_peer) {
    api::messages_deleteParticipantReaction req;
    req.peer = co_await resolve_peer_async(peer);
    req.msg_id = msg_id;
    req.participant = co_await resolve_peer_async(participant_peer);
    co_return co_await api().messages().deleteParticipantReaction(req);
}

awaitable<std::shared_ptr<api::Imessages_Messages>> TelegramClient::get_personal_channel_history(
    const std::string& user_peer, int32_t limit, int32_t max_id, int32_t min_id, int64_t hash) {
    api::messages_getPersonalChannelHistory req;
    req.user_id = co_await resolve_input_user_async(user_peer, "get_personal_channel_history");
    req.limit = limit;
    req.max_id = max_id;
    req.min_id = min_id;
    req.hash = hash;
    co_return co_await api().messages().getPersonalChannelHistory(req);
}

awaitable<std::shared_ptr<api::Imessages_Messages>> TelegramClient::get_rich_message(
    const std::string& peer, int32_t msg_id) {
    api::messages_getRichMessage req;
    req.peer = co_await resolve_peer_async(peer);
    req.id = msg_id;
    co_return co_await api().messages().getRichMessage(req);
}

awaitable<std::shared_ptr<api::Imessages_TranslatedRichMessage>>
TelegramClient::translate_rich_message(
    const std::string& to_lang,
    const std::optional<std::string>& peer,
    const std::optional<std::vector<int32_t>>& msg_ids,
    const std::optional<std::vector<std::shared_ptr<api::IInputRichMessage>>>& text,
    const std::optional<std::string>& tone) {
    api::messages_translateRichMessage req;
    if (peer.has_value() && !peer->empty()) {
        req.peer = co_await resolve_peer_async(*peer);
    }
    req.id = msg_ids;
    req.text = text;
    req.to_lang = to_lang;
    req.tone = tone;
    co_return co_await api().messages().translateRichMessage(req);
}

awaitable<std::shared_ptr<api::Imessages_ComposedRichMessageWithAI>>
TelegramClient::compose_rich_message_with_ai(
    std::shared_ptr<api::IInputRichMessage> text,
    bool proofread,
    bool emojify,
    const std::optional<std::string>& translate_to_lang,
    std::shared_ptr<api::IInputAiComposeTone> tone) {
    api::messages_composeRichMessageWithAI req;
    req.proofread = proofread;
    req.emojify = emojify;
    if (text) req.text = std::move(text);
    req.translate_to_lang = translate_to_lang;
    if (tone) req.tone = std::move(tone);
    co_return co_await api().messages().composeRichMessageWithAI(req);
}

awaitable<std::shared_ptr<api::IWebViewResult>> TelegramClient::request_chat_join_web_view(
    int64_t query_id,
    const std::string& platform,
    const std::optional<std::string>& theme_params_json) {
    api::messages_requestChatJoinWebView req;
    req.query_id = query_id;
    if (theme_params_json.has_value()) req.theme_params = make_data_json(*theme_params_json);
    req.platform = platform;
    co_return co_await api().messages().requestChatJoinWebView(req);
}

awaitable<bool> TelegramClient::report_feed_events(
    const std::vector<std::shared_ptr<api::IInputFeedEvent>>& events) {
    api::messages_reportFeedEvents req;
    req.events = events;
    co_return co_await api().messages().reportFeedEvents(req);
}

awaitable<std::shared_ptr<api::ITLObject>> TelegramClient::invoke_after_msg(
    int64_t msg_id, std::shared_ptr<api::ITLObject> query) {
    api::invokeAfterMsg req;
    req.msg_id = msg_id;
    req.query = std::move(query);
    co_return co_await api().invokeAfterMsg(req);
}

awaitable<std::shared_ptr<api::ITLObject>> TelegramClient::invoke_after_msgs(
    const std::vector<int64_t>& msg_ids, std::shared_ptr<api::ITLObject> query) {
    api::invokeAfterMsgs req;
    req.msg_ids = msg_ids;
    req.query = std::move(query);
    co_return co_await api().invokeAfterMsgs(req);
}

awaitable<std::shared_ptr<api::ITLObject>> TelegramClient::invoke_without_updates(
    std::shared_ptr<api::ITLObject> query) {
    api::invokeWithoutUpdates req;
    req.query = std::move(query);
    co_return co_await api().invokeWithoutUpdates(req);
}

awaitable<std::shared_ptr<api::ITLObject>> TelegramClient::invoke_with_messages_range(
    int32_t min_id, int32_t max_id, std::shared_ptr<api::ITLObject> query) {
    api::invokeWithMessagesRange req;
    auto rng = std::make_shared<api::messageRange>();
    rng->min_id = min_id;
    rng->max_id = max_id;
    req.range = std::move(rng);
    req.query = std::move(query);
    co_return co_await api().invokeWithMessagesRange(req);
}

awaitable<std::shared_ptr<api::ITLObject>> TelegramClient::invoke_with_takeout(
    int64_t takeout_id, std::shared_ptr<api::ITLObject> query) {
    api::invokeWithTakeout req;
    req.takeout_id = takeout_id;
    req.query = std::move(query);
    co_return co_await api().invokeWithTakeout(req);
}

awaitable<std::shared_ptr<api::ITLObject>> TelegramClient::invoke_with_business_connection(
    const std::string& connection_id, std::shared_ptr<api::ITLObject> query) {
    api::invokeWithBusinessConnection req;
    req.connection_id = connection_id;
    req.query = std::move(query);
    co_return co_await api().invokeWithBusinessConnection(req);
}

awaitable<std::shared_ptr<api::ITLObject>> TelegramClient::invoke_with_google_play_integrity(
    const std::string& nonce, const std::string& token, std::shared_ptr<api::ITLObject> query) {
    api::invokeWithGooglePlayIntegrity req;
    req.nonce = nonce;
    req.token = token;
    req.query = std::move(query);
    co_return co_await api().invokeWithGooglePlayIntegrity(req);
}

awaitable<std::shared_ptr<api::ITLObject>> TelegramClient::invoke_with_apns_secret(
    const std::string& nonce, const std::string& secret, std::shared_ptr<api::ITLObject> query) {
    api::invokeWithApnsSecret req;
    req.nonce = nonce;
    req.secret = secret;
    req.query = std::move(query);
    co_return co_await api().invokeWithApnsSecret(req);
}

awaitable<std::shared_ptr<api::ITLObject>> TelegramClient::invoke_with_recaptcha(
    const std::string& token, std::shared_ptr<api::ITLObject> query) {
    api::invokeWithReCaptcha req;
    req.token = token;
    req.query = std::move(query);
    co_return co_await api().invokeWithReCaptcha(req);
}

awaitable<bool> TelegramClient::save_file_part(
    int64_t file_id, int32_t file_part, const std::vector<uint8_t>& bytes) {
    api::upload_saveFilePart req;
    req.file_id = file_id;
    req.file_part = file_part;
    req.bytes = bytes;
    co_return co_await api().upload().saveFilePart(req);
}

awaitable<std::shared_ptr<api::Iupload_File>> TelegramClient::get_file_chunk(
    std::shared_ptr<api::IInputFileLocation> location,
    int64_t offset,
    int32_t limit,
    bool precise,
    bool cdn_supported) {
    api::upload_getFile req;
    req.precise = precise;
    req.cdn_supported = cdn_supported;
    req.location = std::move(location);
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().upload().getFile(req);
}

awaitable<bool> TelegramClient::save_big_file_part(
    int64_t file_id,
    int32_t file_part,
    int32_t file_total_parts,
    const std::vector<uint8_t>& bytes) {
    api::upload_saveBigFilePart req;
    req.file_id = file_id;
    req.file_part = file_part;
    req.file_total_parts = file_total_parts;
    req.bytes = bytes;
    co_return co_await api().upload().saveBigFilePart(req);
}

awaitable<std::shared_ptr<api::Iupload_WebFile>> TelegramClient::get_web_file(
    std::shared_ptr<api::IInputWebFileLocation> location, int32_t offset, int32_t limit) {
    api::upload_getWebFile req;
    req.location = std::move(location);
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().upload().getWebFile(req);
}

awaitable<std::shared_ptr<api::Iupload_CdnFile>> TelegramClient::get_cdn_file(
    const std::vector<uint8_t>& file_token, int64_t offset, int32_t limit) {
    api::upload_getCdnFile req;
    req.file_token = file_token;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().upload().getCdnFile(req);
}

awaitable<std::vector<std::shared_ptr<api::IFileHash>>> TelegramClient::reupload_cdn_file(
    const std::vector<uint8_t>& file_token, const std::vector<uint8_t>& request_token) {
    api::upload_reuploadCdnFile req;
    req.file_token = file_token;
    req.request_token = request_token;
    co_return co_await api().upload().reuploadCdnFile(req);
}

awaitable<std::vector<std::shared_ptr<api::IFileHash>>> TelegramClient::get_cdn_file_hashes(
    const std::vector<uint8_t>& file_token, int64_t offset) {
    api::upload_getCdnFileHashes req;
    req.file_token = file_token;
    req.offset = offset;
    co_return co_await api().upload().getCdnFileHashes(req);
}

awaitable<std::vector<std::shared_ptr<api::IFileHash>>> TelegramClient::get_file_hashes(
    std::shared_ptr<api::IInputFileLocation> location, int64_t offset) {
    api::upload_getFileHashes req;
    req.location = std::move(location);
    req.offset = offset;
    co_return co_await api().upload().getFileHashes(req);
}

awaitable<std::shared_ptr<api::IDataJSON>> TelegramClient::get_call_config() {
    api::phone_getCallConfig req;
    co_return co_await api().phone().getCallConfig(req);
}

awaitable<std::shared_ptr<api::Iphone_PhoneCall>> TelegramClient::request_call(
    const std::string& user_peer,
    int32_t random_id,
    const std::vector<uint8_t>& g_a_hash,
    std::shared_ptr<api::IPhoneCallProtocol> protocol,
    bool video) {
    api::phone_requestCall req;
    req.video = video;
    req.user_id = co_await resolve_input_user_async(user_peer, "request_call");
    req.random_id = random_id != 0 ? random_id
        : static_cast<int32_t>(crypto::random_uint64() & 0x7fffffffU);
    req.g_a_hash = g_a_hash;
    req.protocol = std::move(protocol);
    co_return co_await api().phone().requestCall(req);
}

awaitable<std::shared_ptr<api::Iphone_PhoneCall>> TelegramClient::accept_call(
    int64_t call_id,
    int64_t access_hash,
    const std::vector<uint8_t>& g_b,
    std::shared_ptr<api::IPhoneCallProtocol> protocol) {
    api::phone_acceptCall req;
    req.peer = make_input_phone_call(call_id, access_hash);
    req.g_b = g_b;
    req.protocol = std::move(protocol);
    co_return co_await api().phone().acceptCall(req);
}

awaitable<std::shared_ptr<api::Iphone_PhoneCall>> TelegramClient::confirm_call(
    int64_t call_id,
    int64_t access_hash,
    const std::vector<uint8_t>& g_a,
    int64_t key_fingerprint,
    std::shared_ptr<api::IPhoneCallProtocol> protocol) {
    api::phone_confirmCall req;
    req.peer = make_input_phone_call(call_id, access_hash);
    req.g_a = g_a;
    req.key_fingerprint = key_fingerprint;
    req.protocol = std::move(protocol);
    co_return co_await api().phone().confirmCall(req);
}

awaitable<bool> TelegramClient::received_call(int64_t call_id, int64_t access_hash) {
    api::phone_receivedCall req;
    req.peer = make_input_phone_call(call_id, access_hash);
    co_return co_await api().phone().receivedCall(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::discard_call(
    int64_t call_id,
    int64_t access_hash,
    int32_t duration,
    std::shared_ptr<api::IPhoneCallDiscardReason> reason,
    int64_t connection_id,
    bool video) {
    api::phone_discardCall req;
    req.video = video;
    req.peer = make_input_phone_call(call_id, access_hash);
    req.duration = duration;
    req.reason = std::move(reason);
    req.connection_id = connection_id;
    co_return co_await api().phone().discardCall(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::set_call_rating(
    int64_t call_id,
    int64_t access_hash,
    int32_t rating,
    const std::string& comment,
    bool user_initiative) {
    api::phone_setCallRating req;
    req.user_initiative = user_initiative;
    req.peer = make_input_phone_call(call_id, access_hash);
    req.rating = rating;
    req.comment = comment;
    co_return co_await api().phone().setCallRating(req);
}

awaitable<bool> TelegramClient::save_call_debug(
    int64_t call_id, int64_t access_hash, const std::string& debug_json) {
    api::phone_saveCallDebug req;
    req.peer = make_input_phone_call(call_id, access_hash);
    req.debug = make_data_json(debug_json);
    co_return co_await api().phone().saveCallDebug(req);
}

awaitable<bool> TelegramClient::send_call_signaling_data(
    int64_t call_id, int64_t access_hash, const std::vector<uint8_t>& data) {
    api::phone_sendSignalingData req;
    req.peer = make_input_phone_call(call_id, access_hash);
    req.data = data;
    co_return co_await api().phone().sendSignalingData(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::create_group_call(
    const std::string& peer,
    const std::optional<std::string>& title,
    std::optional<int32_t> schedule_date,
    bool rtmp_stream,
    int32_t random_id) {
    api::phone_createGroupCall req;
    req.rtmp_stream = rtmp_stream;
    req.peer = co_await resolve_peer_async(peer);
    req.random_id = random_id != 0 ? random_id
        : static_cast<int32_t>(crypto::random_uint64() & 0x7fffffffU);
    req.title = title;
    req.schedule_date = schedule_date;
    co_return co_await api().phone().createGroupCall(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::join_group_call(
    int64_t call_id,
    int64_t access_hash,
    const std::string& join_as_peer,
    const std::string& params_json,
    bool muted,
    bool video_stopped,
    const std::optional<std::string>& invite_hash,
    const std::optional<std::array<uint8_t, 32>>& public_key,
    const std::optional<std::vector<uint8_t>>& block) {
    api::phone_joinGroupCall req;
    req.muted = muted;
    req.video_stopped = video_stopped;
    req.call = make_input_group_call(call_id, access_hash);
    req.join_as = co_await resolve_peer_async(join_as_peer);
    req.invite_hash = invite_hash;
    req.public_key = public_key;
    req.block = block;
    req.params = make_data_json(params_json);
    co_return co_await api().phone().joinGroupCall(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::leave_group_call(
    int64_t call_id, int64_t access_hash, int32_t source) {
    api::phone_leaveGroupCall req;
    req.call = make_input_group_call(call_id, access_hash);
    req.source = source;
    co_return co_await api().phone().leaveGroupCall(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::invite_to_group_call(
    int64_t call_id, int64_t access_hash, const std::vector<std::string>& user_peers) {
    api::phone_inviteToGroupCall req;
    req.call = make_input_group_call(call_id, access_hash);
    req.users = co_await resolve_input_users_async(user_peers, "invite_to_group_call");
    co_return co_await api().phone().inviteToGroupCall(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::discard_group_call(
    int64_t call_id, int64_t access_hash) {
    api::phone_discardGroupCall req;
    req.call = make_input_group_call(call_id, access_hash);
    co_return co_await api().phone().discardGroupCall(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_group_call_settings(
    int64_t call_id,
    int64_t access_hash,
    bool reset_invite_hash,
    std::optional<bool> join_muted,
    std::optional<bool> messages_enabled,
    std::optional<int64_t> send_paid_messages_stars) {
    api::phone_toggleGroupCallSettings req;
    req.reset_invite_hash = reset_invite_hash;
    req.call = make_input_group_call(call_id, access_hash);
    req.join_muted = join_muted;
    req.messages_enabled = messages_enabled;
    req.send_paid_messages_stars = send_paid_messages_stars;
    co_return co_await api().phone().toggleGroupCallSettings(req);
}

awaitable<std::shared_ptr<api::Iphone_GroupCall>> TelegramClient::get_group_call(
    int64_t call_id, int64_t access_hash, int32_t limit) {
    api::phone_getGroupCall req;
    req.call = make_input_group_call(call_id, access_hash);
    req.limit = limit;
    co_return co_await api().phone().getGroupCall(req);
}

awaitable<std::shared_ptr<api::Iphone_GroupParticipants>>
TelegramClient::get_group_call_participants(
    int64_t call_id,
    int64_t access_hash,
    const std::vector<std::string>& participant_peers,
    const std::vector<int32_t>& sources,
    const std::string& offset,
    int32_t limit) {
    api::phone_getGroupParticipants req;
    req.call = make_input_group_call(call_id, access_hash);
    req.ids = co_await resolve_peers_async(participant_peers);
    req.sources = sources;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().phone().getGroupParticipants(req);
}

awaitable<std::vector<int32_t>> TelegramClient::check_group_call(
    int64_t call_id, int64_t access_hash, const std::vector<int32_t>& sources) {
    api::phone_checkGroupCall req;
    req.call = make_input_group_call(call_id, access_hash);
    req.sources = sources;
    co_return co_await api().phone().checkGroupCall(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_group_call_record(
    int64_t call_id,
    int64_t access_hash,
    bool start,
    bool video,
    const std::optional<std::string>& title,
    std::optional<bool> video_portrait) {
    api::phone_toggleGroupCallRecord req;
    req.start = start;
    req.video = video;
    req.call = make_input_group_call(call_id, access_hash);
    req.title = title;
    req.video_portrait = video_portrait;
    co_return co_await api().phone().toggleGroupCallRecord(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_group_call_participant(
    int64_t call_id,
    int64_t access_hash,
    const std::string& participant_peer,
    std::optional<bool> muted,
    std::optional<int32_t> volume,
    std::optional<bool> raise_hand,
    std::optional<bool> video_stopped,
    std::optional<bool> video_paused,
    std::optional<bool> presentation_paused) {
    api::phone_editGroupCallParticipant req;
    req.call = make_input_group_call(call_id, access_hash);
    req.participant = co_await resolve_peer_async(participant_peer);
    req.muted = muted;
    req.volume = volume;
    req.raise_hand = raise_hand;
    req.video_stopped = video_stopped;
    req.video_paused = video_paused;
    req.presentation_paused = presentation_paused;
    co_return co_await api().phone().editGroupCallParticipant(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::edit_group_call_title(
    int64_t call_id, int64_t access_hash, const std::string& title) {
    api::phone_editGroupCallTitle req;
    req.call = make_input_group_call(call_id, access_hash);
    req.title = title;
    co_return co_await api().phone().editGroupCallTitle(req);
}

awaitable<std::shared_ptr<api::Iphone_JoinAsPeers>> TelegramClient::get_group_call_join_as(
    const std::string& peer) {
    api::phone_getGroupCallJoinAs req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().phone().getGroupCallJoinAs(req);
}

awaitable<std::shared_ptr<api::Iphone_ExportedGroupCallInvite>>
TelegramClient::export_group_call_invite(
    int64_t call_id, int64_t access_hash, bool can_self_unmute) {
    api::phone_exportGroupCallInvite req;
    req.can_self_unmute = can_self_unmute;
    req.call = make_input_group_call(call_id, access_hash);
    co_return co_await api().phone().exportGroupCallInvite(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_group_call_start_subscription(
    int64_t call_id, int64_t access_hash, bool subscribed) {
    api::phone_toggleGroupCallStartSubscription req;
    req.call = make_input_group_call(call_id, access_hash);
    req.subscribed = subscribed;
    co_return co_await api().phone().toggleGroupCallStartSubscription(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::start_scheduled_group_call(
    int64_t call_id, int64_t access_hash) {
    api::phone_startScheduledGroupCall req;
    req.call = make_input_group_call(call_id, access_hash);
    co_return co_await api().phone().startScheduledGroupCall(req);
}

awaitable<bool> TelegramClient::save_default_group_call_join_as(
    const std::string& peer, const std::string& join_as_peer) {
    api::phone_saveDefaultGroupCallJoinAs req;
    req.peer = co_await resolve_peer_async(peer);
    req.join_as = co_await resolve_peer_async(join_as_peer);
    co_return co_await api().phone().saveDefaultGroupCallJoinAs(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::join_group_call_presentation(
    int64_t call_id, int64_t access_hash, const std::string& params_json) {
    api::phone_joinGroupCallPresentation req;
    req.call = make_input_group_call(call_id, access_hash);
    req.params = make_data_json(params_json);
    co_return co_await api().phone().joinGroupCallPresentation(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::leave_group_call_presentation(
    int64_t call_id, int64_t access_hash) {
    api::phone_leaveGroupCallPresentation req;
    req.call = make_input_group_call(call_id, access_hash);
    co_return co_await api().phone().leaveGroupCallPresentation(req);
}

awaitable<std::shared_ptr<api::Iphone_GroupCallStreamChannels>>
TelegramClient::get_group_call_stream_channels(int64_t call_id, int64_t access_hash) {
    api::phone_getGroupCallStreamChannels req;
    req.call = make_input_group_call(call_id, access_hash);
    co_return co_await api().phone().getGroupCallStreamChannels(req);
}

awaitable<std::shared_ptr<api::Iphone_GroupCallStreamRtmpUrl>>
TelegramClient::get_group_call_stream_rtmp_url(
    const std::string& peer, bool revoke, bool live_story) {
    api::phone_getGroupCallStreamRtmpUrl req;
    req.live_story = live_story;
    req.peer = co_await resolve_peer_async(peer);
    req.revoke = revoke;
    co_return co_await api().phone().getGroupCallStreamRtmpUrl(req);
}

awaitable<bool> TelegramClient::save_call_log(
    int64_t call_id, int64_t access_hash, const std::string& file_path) {
    api::phone_saveCallLog req;
    req.peer = make_input_phone_call(call_id, access_hash);
    req.file = co_await upload_file(file_path);
    co_return co_await api().phone().saveCallLog(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::create_conference_call(
    bool muted,
    bool video_stopped,
    bool join,
    int32_t random_id,
    const std::optional<std::array<uint8_t, 32>>& public_key,
    const std::optional<std::vector<uint8_t>>& block,
    const std::optional<std::string>& params_json) {
    api::phone_createConferenceCall req;
    req.muted = muted;
    req.video_stopped = video_stopped;
    req.join = join;
    req.random_id = random_id != 0 ? random_id
        : static_cast<int32_t>(crypto::random_uint64() & 0x7fffffffU);
    req.public_key = public_key;
    req.block = block;
    if (params_json.has_value()) req.params = make_data_json(*params_json);
    co_return co_await api().phone().createConferenceCall(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::delete_conference_call_participants(
    int64_t call_id,
    int64_t access_hash,
    const std::vector<int64_t>& ids,
    const std::vector<uint8_t>& block,
    bool only_left,
    bool kick) {
    api::phone_deleteConferenceCallParticipants req;
    req.only_left = only_left;
    req.kick = kick;
    req.call = make_input_group_call(call_id, access_hash);
    req.ids = ids;
    req.block = block;
    co_return co_await api().phone().deleteConferenceCallParticipants(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_conference_call_broadcast(
    int64_t call_id, int64_t access_hash, const std::vector<uint8_t>& block) {
    api::phone_sendConferenceCallBroadcast req;
    req.call = make_input_group_call(call_id, access_hash);
    req.block = block;
    co_return co_await api().phone().sendConferenceCallBroadcast(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::invite_conference_call_participant(
    int64_t call_id, int64_t access_hash, const std::string& user_peer, bool video) {
    api::phone_inviteConferenceCallParticipant req;
    req.video = video;
    req.call = make_input_group_call(call_id, access_hash);
    req.user_id = co_await resolve_input_user_async(user_peer, "invite_conference_call_participant");
    co_return co_await api().phone().inviteConferenceCallParticipant(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::decline_conference_call_invite(
    int32_t msg_id) {
    api::phone_declineConferenceCallInvite req;
    req.msg_id = msg_id;
    co_return co_await api().phone().declineConferenceCallInvite(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_group_call_chain_blocks(
    int64_t call_id, int64_t access_hash, int32_t sub_chain_id, int32_t offset, int32_t limit) {
    api::phone_getGroupCallChainBlocks req;
    req.call = make_input_group_call(call_id, access_hash);
    req.sub_chain_id = sub_chain_id;
    req.offset = offset;
    req.limit = limit;
    co_return co_await api().phone().getGroupCallChainBlocks(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::send_group_call_message(
    int64_t call_id,
    int64_t access_hash,
    const std::string& message_html,
    std::optional<int64_t> allow_paid_stars,
    const std::optional<std::string>& send_as_peer) {
    api::phone_sendGroupCallMessage req;
    req.call = make_input_group_call(call_id, access_hash);
    req.random_id = static_cast<int64_t>(crypto::random_uint64());
    req.message = make_text_with_entities_from_html(message_html);
    req.allow_paid_stars = allow_paid_stars;
    if (send_as_peer.has_value() && !send_as_peer->empty()) {
        req.send_as = co_await resolve_peer_async(*send_as_peer);
    }
    co_return co_await api().phone().sendGroupCallMessage(req);
}

awaitable<bool> TelegramClient::send_group_call_encrypted_message(
    int64_t call_id, int64_t access_hash, const std::vector<uint8_t>& encrypted_message) {
    api::phone_sendGroupCallEncryptedMessage req;
    req.call = make_input_group_call(call_id, access_hash);
    req.encrypted_message = encrypted_message;
    co_return co_await api().phone().sendGroupCallEncryptedMessage(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::delete_group_call_messages(
    int64_t call_id,
    int64_t access_hash,
    const std::vector<int32_t>& msg_ids,
    bool report_spam) {
    api::phone_deleteGroupCallMessages req;
    req.report_spam = report_spam;
    req.call = make_input_group_call(call_id, access_hash);
    req.messages = msg_ids;
    co_return co_await api().phone().deleteGroupCallMessages(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::delete_group_call_participant_messages(
    int64_t call_id,
    int64_t access_hash,
    const std::string& participant_peer,
    bool report_spam) {
    api::phone_deleteGroupCallParticipantMessages req;
    req.report_spam = report_spam;
    req.call = make_input_group_call(call_id, access_hash);
    req.participant = co_await resolve_peer_async(participant_peer);
    co_return co_await api().phone().deleteGroupCallParticipantMessages(req);
}

awaitable<std::shared_ptr<api::Iphone_GroupCallStars>> TelegramClient::get_group_call_stars(
    int64_t call_id, int64_t access_hash) {
    api::phone_getGroupCallStars req;
    req.call = make_input_group_call(call_id, access_hash);
    co_return co_await api().phone().getGroupCallStars(req);
}

awaitable<bool> TelegramClient::save_group_call_default_send_as(
    int64_t call_id, int64_t access_hash, const std::string& send_as_peer) {
    api::phone_saveDefaultSendAs req;
    req.call = make_input_group_call(call_id, access_hash);
    req.send_as = co_await resolve_peer_async(send_as_peer);
    co_return co_await api().phone().saveDefaultSendAs(req);
}

awaitable<bool> TelegramClient::register_device(
    int32_t token_type,
    const std::string& token,
    bool app_sandbox,
    const std::vector<uint8_t>& secret,
    const std::vector<int64_t>& other_uids,
    bool no_muted) {
    api::account_registerDevice req;
    req.no_muted = no_muted;
    req.token_type = token_type;
    req.token = token;
    req.app_sandbox = app_sandbox;
    req.secret = secret;
    req.other_uids = other_uids;
    co_return co_await api().account().registerDevice(req);
}

awaitable<bool> TelegramClient::unregister_device(
    int32_t token_type, const std::string& token, const std::vector<int64_t>& other_uids) {
    api::account_unregisterDevice req;
    req.token_type = token_type;
    req.token = token;
    req.other_uids = other_uids;
    co_return co_await api().account().unregisterDevice(req);
}

awaitable<std::shared_ptr<api::Iaccount_WallPapers>> TelegramClient::get_wallpapers(
    int64_t hash) {
    api::account_getWallPapers req;
    req.hash = hash;
    co_return co_await api().account().getWallPapers(req);
}

awaitable<bool> TelegramClient::report_peer(
    const std::string& peer,
    std::shared_ptr<api::IReportReason> reason,
    const std::string& message) {
    api::account_reportPeer req;
    req.peer = co_await resolve_peer_async(peer);
    req.reason = std::move(reason);
    req.message = message;
    co_return co_await api().account().reportPeer(req);
}

awaitable<bool> TelegramClient::delete_account(
    const std::string& reason, const std::string& password) {
    api::account_deleteAccount req;
    req.reason = reason;
    if (!password.empty()) {
        req.password = co_await build_srp_password_async(password);
    }
    co_return co_await api().account().deleteAccount(req);
}

awaitable<std::shared_ptr<api::Iauth_SentCode>> TelegramClient::send_change_phone_code(
    const std::string& phone_number, std::shared_ptr<api::ICodeSettings> settings) {
    api::account_sendChangePhoneCode req;
    req.phone_number = phone_number;
    req.settings = make_code_settings_or_default(std::move(settings));
    co_return co_await api().account().sendChangePhoneCode(req);
}

awaitable<std::shared_ptr<api::IUser>> TelegramClient::change_phone(
    const std::string& phone_number,
    const std::string& phone_code_hash,
    const std::string& phone_code) {
    api::account_changePhone req;
    req.phone_number = phone_number;
    req.phone_code_hash = phone_code_hash;
    req.phone_code = phone_code;
    co_return co_await api().account().changePhone(req);
}

awaitable<bool> TelegramClient::update_device_locked(int32_t period_seconds) {
    api::account_updateDeviceLocked req;
    req.period = period_seconds;
    co_return co_await api().account().updateDeviceLocked(req);
}

awaitable<bool> TelegramClient::reset_authorization(int64_t hash) {
    api::account_resetAuthorization req;
    req.hash = hash;
    co_return co_await api().account().resetAuthorization(req);
}

awaitable<std::shared_ptr<api::Iaccount_PasswordSettings>> TelegramClient::get_password_settings(
    const std::string& password) {
    api::account_getPasswordSettings req;
    req.password = co_await build_srp_password_async(password);
    co_return co_await api().account().getPasswordSettings(req);
}

awaitable<bool> TelegramClient::update_password_settings(
    const std::string& password,
    std::shared_ptr<api::Iaccount_PasswordInputSettings> new_settings) {
    api::account_updatePasswordSettings req;
    req.password = co_await build_srp_password_async(password);
    req.new_settings = std::move(new_settings);
    co_return co_await api().account().updatePasswordSettings(req);
}

awaitable<std::shared_ptr<api::Iauth_SentCode>> TelegramClient::send_confirm_phone_code(
    const std::string& hash, std::shared_ptr<api::ICodeSettings> settings) {
    api::account_sendConfirmPhoneCode req;
    req.hash = hash;
    req.settings = make_code_settings_or_default(std::move(settings));
    co_return co_await api().account().sendConfirmPhoneCode(req);
}

awaitable<bool> TelegramClient::confirm_phone(
    const std::string& phone_code_hash, const std::string& phone_code) {
    api::account_confirmPhone req;
    req.phone_code_hash = phone_code_hash;
    req.phone_code = phone_code;
    co_return co_await api().account().confirmPhone(req);
}

awaitable<std::shared_ptr<api::Iaccount_TmpPassword>> TelegramClient::get_tmp_password(
    const std::string& password, int32_t period_seconds) {
    api::account_getTmpPassword req;
    req.password = co_await build_srp_password_async(password);
    req.period = period_seconds;
    co_return co_await api().account().getTmpPassword(req);
}

awaitable<std::shared_ptr<api::Iaccount_WebAuthorizations>>
TelegramClient::get_web_authorizations() {
    api::account_getWebAuthorizations req;
    co_return co_await api().account().getWebAuthorizations(req);
}

awaitable<bool> TelegramClient::reset_web_authorization(int64_t hash) {
    api::account_resetWebAuthorization req;
    req.hash = hash;
    co_return co_await api().account().resetWebAuthorization(req);
}

awaitable<bool> TelegramClient::reset_web_authorizations() {
    api::account_resetWebAuthorizations req;
    co_return co_await api().account().resetWebAuthorizations(req);
}

awaitable<std::vector<std::shared_ptr<api::ISecureValue>>>
TelegramClient::get_all_secure_values() {
    api::account_getAllSecureValues req;
    co_return co_await api().account().getAllSecureValues(req);
}

awaitable<std::vector<std::shared_ptr<api::ISecureValue>>> TelegramClient::get_secure_value(
    const std::vector<std::shared_ptr<api::ISecureValueType>>& types) {
    api::account_getSecureValue req;
    req.types = types;
    co_return co_await api().account().getSecureValue(req);
}

awaitable<std::shared_ptr<api::ISecureValue>> TelegramClient::save_secure_value(
    std::shared_ptr<api::IInputSecureValue> value, int64_t secure_secret_id) {
    api::account_saveSecureValue req;
    req.value = std::move(value);
    req.secure_secret_id = secure_secret_id;
    co_return co_await api().account().saveSecureValue(req);
}

awaitable<bool> TelegramClient::delete_secure_value(
    const std::vector<std::shared_ptr<api::ISecureValueType>>& types) {
    api::account_deleteSecureValue req;
    req.types = types;
    co_return co_await api().account().deleteSecureValue(req);
}

awaitable<std::shared_ptr<api::Iaccount_AuthorizationForm>>
TelegramClient::get_authorization_form(
    int64_t bot_id, const std::string& scope, const std::string& public_key) {
    api::account_getAuthorizationForm req;
    req.bot_id = bot_id;
    req.scope = scope;
    req.public_key = public_key;
    co_return co_await api().account().getAuthorizationForm(req);
}

awaitable<bool> TelegramClient::accept_authorization(
    int64_t bot_id,
    const std::string& scope,
    const std::string& public_key,
    const std::vector<std::shared_ptr<api::ISecureValueHash>>& value_hashes,
    std::shared_ptr<api::ISecureCredentialsEncrypted> credentials) {
    api::account_acceptAuthorization req;
    req.bot_id = bot_id;
    req.scope = scope;
    req.public_key = public_key;
    req.value_hashes = value_hashes;
    req.credentials = std::move(credentials);
    co_return co_await api().account().acceptAuthorization(req);
}

awaitable<std::shared_ptr<api::Iauth_SentCode>> TelegramClient::send_verify_phone_code(
    const std::string& phone_number, std::shared_ptr<api::ICodeSettings> settings) {
    api::account_sendVerifyPhoneCode req;
    req.phone_number = phone_number;
    req.settings = make_code_settings_or_default(std::move(settings));
    co_return co_await api().account().sendVerifyPhoneCode(req);
}

awaitable<bool> TelegramClient::verify_phone(
    const std::string& phone_number,
    const std::string& phone_code_hash,
    const std::string& phone_code) {
    api::account_verifyPhone req;
    req.phone_number = phone_number;
    req.phone_code_hash = phone_code_hash;
    req.phone_code = phone_code;
    co_return co_await api().account().verifyPhone(req);
}

awaitable<std::shared_ptr<api::Iaccount_SentEmailCode>> TelegramClient::send_verify_email_code(
    std::shared_ptr<api::IEmailVerifyPurpose> purpose, const std::string& email) {
    api::account_sendVerifyEmailCode req;
    req.purpose = std::move(purpose);
    req.email = email;
    co_return co_await api().account().sendVerifyEmailCode(req);
}

awaitable<std::shared_ptr<api::Iaccount_EmailVerified>> TelegramClient::verify_email(
    std::shared_ptr<api::IEmailVerifyPurpose> purpose,
    std::shared_ptr<api::IEmailVerification> verification) {
    api::account_verifyEmail req;
    req.purpose = std::move(purpose);
    req.verification = std::move(verification);
    co_return co_await api().account().verifyEmail(req);
}

awaitable<std::shared_ptr<api::Iaccount_Takeout>> TelegramClient::init_takeout_session(
    bool contacts,
    bool message_users,
    bool message_chats,
    bool message_megagroups,
    bool message_channels,
    bool files,
    std::optional<int64_t> file_max_size) {
    api::account_initTakeoutSession req;
    req.contacts = contacts;
    req.message_users = message_users;
    req.message_chats = message_chats;
    req.message_megagroups = message_megagroups;
    req.message_channels = message_channels;
    req.files = files;
    req.file_max_size = file_max_size;
    co_return co_await api().account().initTakeoutSession(req);
}

awaitable<bool> TelegramClient::finish_takeout_session(bool success) {
    api::account_finishTakeoutSession req;
    req.success = success;
    co_return co_await api().account().finishTakeoutSession(req);
}

awaitable<bool> TelegramClient::confirm_password_email(const std::string& code) {
    api::account_confirmPasswordEmail req;
    req.code = code;
    co_return co_await api().account().confirmPasswordEmail(req);
}

awaitable<bool> TelegramClient::resend_password_email() {
    api::account_resendPasswordEmail req;
    co_return co_await api().account().resendPasswordEmail(req);
}

awaitable<bool> TelegramClient::cancel_password_email() {
    api::account_cancelPasswordEmail req;
    co_return co_await api().account().cancelPasswordEmail(req);
}

awaitable<bool> TelegramClient::get_contact_sign_up_notification() {
    api::account_getContactSignUpNotification req;
    co_return co_await api().account().getContactSignUpNotification(req);
}

awaitable<bool> TelegramClient::set_contact_sign_up_notification(bool silent) {
    api::account_setContactSignUpNotification req;
    req.silent = silent;
    co_return co_await api().account().setContactSignUpNotification(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_notify_exceptions(
    bool compare_sound, bool compare_stories, std::shared_ptr<api::IInputNotifyPeer> peer) {
    api::account_getNotifyExceptions req;
    req.compare_sound = compare_sound;
    req.compare_stories = compare_stories;
    if (peer) req.peer = std::move(peer);
    co_return co_await api().account().getNotifyExceptions(req);
}

awaitable<std::shared_ptr<api::IWallPaper>> TelegramClient::get_wallpaper(
    std::shared_ptr<api::IInputWallPaper> wallpaper) {
    api::account_getWallPaper req;
    req.wallpaper = std::move(wallpaper);
    co_return co_await api().account().getWallPaper(req);
}

awaitable<std::shared_ptr<api::IWallPaper>> TelegramClient::upload_wallpaper(
    const std::string& file_path,
    const std::string& mime_type,
    std::shared_ptr<api::IWallPaperSettings> settings,
    bool for_chat) {
    api::account_uploadWallPaper req;
    req.for_chat = for_chat;
    req.file = co_await upload_file(file_path);
    req.mime_type = mime_type;
    req.settings = std::move(settings);
    co_return co_await api().account().uploadWallPaper(req);
}

awaitable<bool> TelegramClient::save_wallpaper(
    std::shared_ptr<api::IInputWallPaper> wallpaper,
    std::shared_ptr<api::IWallPaperSettings> settings,
    bool unsave) {
    api::account_saveWallPaper req;
    req.wallpaper = std::move(wallpaper);
    req.unsave = unsave;
    req.settings = std::move(settings);
    co_return co_await api().account().saveWallPaper(req);
}

awaitable<bool> TelegramClient::install_wallpaper(
    std::shared_ptr<api::IInputWallPaper> wallpaper,
    std::shared_ptr<api::IWallPaperSettings> settings) {
    api::account_installWallPaper req;
    req.wallpaper = std::move(wallpaper);
    req.settings = std::move(settings);
    co_return co_await api().account().installWallPaper(req);
}

awaitable<bool> TelegramClient::reset_wallpapers() {
    api::account_resetWallPapers req;
    co_return co_await api().account().resetWallPapers(req);
}

awaitable<std::shared_ptr<api::Iaccount_AutoDownloadSettings>>
TelegramClient::get_auto_download_settings() {
    api::account_getAutoDownloadSettings req;
    co_return co_await api().account().getAutoDownloadSettings(req);
}

awaitable<bool> TelegramClient::save_auto_download_settings(
    std::shared_ptr<api::IAutoDownloadSettings> settings, bool low, bool high) {
    api::account_saveAutoDownloadSettings req;
    req.low = low;
    req.high = high;
    req.settings = std::move(settings);
    co_return co_await api().account().saveAutoDownloadSettings(req);
}

awaitable<std::shared_ptr<api::IDocument>> TelegramClient::upload_theme(
    const std::string& file_path,
    const std::string& file_name,
    const std::string& mime_type,
    const std::optional<std::string>& thumb_path) {
    api::account_uploadTheme req;
    req.file = co_await upload_file(file_path);
    if (thumb_path.has_value() && !thumb_path->empty()) {
        req.thumb = co_await upload_file(*thumb_path);
    }
    req.file_name = file_name;
    req.mime_type = mime_type;
    co_return co_await api().account().uploadTheme(req);
}

awaitable<std::shared_ptr<api::ITheme>> TelegramClient::create_theme(
    const std::string& slug,
    const std::string& title,
    const std::shared_ptr<api::IDocument>& document,
    const std::optional<std::vector<std::shared_ptr<api::IInputThemeSettings>>>& settings) {
    api::account_createTheme req;
    req.slug = slug;
    req.title = title;
    if (document) req.document = make_input_document(document, "create_theme");
    req.settings = settings;
    co_return co_await api().account().createTheme(req);
}

awaitable<std::shared_ptr<api::ITheme>> TelegramClient::update_theme(
    const std::string& format,
    std::shared_ptr<api::IInputTheme> theme,
    const std::optional<std::string>& slug,
    const std::optional<std::string>& title,
    const std::shared_ptr<api::IDocument>& document,
    const std::optional<std::vector<std::shared_ptr<api::IInputThemeSettings>>>& settings) {
    api::account_updateTheme req;
    req.format = format;
    req.theme = std::move(theme);
    req.slug = slug;
    req.title = title;
    if (document) req.document = make_input_document(document, "update_theme");
    req.settings = settings;
    co_return co_await api().account().updateTheme(req);
}

awaitable<bool> TelegramClient::save_theme(std::shared_ptr<api::IInputTheme> theme, bool unsave) {
    api::account_saveTheme req;
    req.theme = std::move(theme);
    req.unsave = unsave;
    co_return co_await api().account().saveTheme(req);
}

awaitable<bool> TelegramClient::install_theme(
    bool dark,
    std::shared_ptr<api::IInputTheme> theme,
    const std::optional<std::string>& format,
    std::shared_ptr<api::IBaseTheme> base_theme) {
    api::account_installTheme req;
    req.dark = dark;
    if (theme) req.theme = std::move(theme);
    req.format = format;
    if (base_theme) req.base_theme = std::move(base_theme);
    co_return co_await api().account().installTheme(req);
}

awaitable<std::shared_ptr<api::ITheme>> TelegramClient::get_theme(
    const std::string& format, std::shared_ptr<api::IInputTheme> theme) {
    api::account_getTheme req;
    req.format = format;
    req.theme = std::move(theme);
    co_return co_await api().account().getTheme(req);
}

awaitable<std::shared_ptr<api::Iaccount_Themes>> TelegramClient::get_themes(
    const std::string& format, int64_t hash) {
    api::account_getThemes req;
    req.format = format;
    req.hash = hash;
    co_return co_await api().account().getThemes(req);
}

awaitable<bool> TelegramClient::set_content_settings(bool sensitive_enabled) {
    api::account_setContentSettings req;
    req.sensitive_enabled = sensitive_enabled;
    co_return co_await api().account().setContentSettings(req);
}

awaitable<std::shared_ptr<api::Iaccount_ContentSettings>>
TelegramClient::get_content_settings() {
    api::account_getContentSettings req;
    co_return co_await api().account().getContentSettings(req);
}

awaitable<std::vector<std::shared_ptr<api::IWallPaper>>> TelegramClient::get_multi_wallpapers(
    const std::vector<std::shared_ptr<api::IInputWallPaper>>& wallpapers) {
    api::account_getMultiWallPapers req;
    req.wallpapers = wallpapers;
    co_return co_await api().account().getMultiWallPapers(req);
}

awaitable<std::shared_ptr<api::IGlobalPrivacySettings>>
TelegramClient::get_global_privacy_settings() {
    api::account_getGlobalPrivacySettings req;
    co_return co_await api().account().getGlobalPrivacySettings(req);
}

awaitable<bool> TelegramClient::report_profile_photo(
    const std::string& peer,
    const std::shared_ptr<api::IPhoto>& photo,
    std::shared_ptr<api::IReportReason> reason,
    const std::string& message) {
    api::account_reportProfilePhoto req;
    req.peer = co_await resolve_peer_async(peer);
    req.photo_id = make_input_photo(photo, "report_profile_photo");
    req.reason = std::move(reason);
    req.message = message;
    co_return co_await api().account().reportProfilePhoto(req);
}

awaitable<std::shared_ptr<api::Iaccount_ResetPasswordResult>>
TelegramClient::reset_account_password() {
    api::account_resetPassword req;
    co_return co_await api().account().resetPassword(req);
}

awaitable<bool> TelegramClient::decline_password_reset() {
    api::account_declinePasswordReset req;
    co_return co_await api().account().declinePasswordReset(req);
}

awaitable<std::shared_ptr<api::Iaccount_Themes>> TelegramClient::get_chat_themes(int64_t hash) {
    api::account_getChatThemes req;
    req.hash = hash;
    co_return co_await api().account().getChatThemes(req);
}

awaitable<bool> TelegramClient::set_authorization_ttl(int32_t authorization_ttl_days) {
    api::account_setAuthorizationTTL req;
    req.authorization_ttl_days = authorization_ttl_days;
    co_return co_await api().account().setAuthorizationTTL(req);
}

awaitable<bool> TelegramClient::change_authorization_settings(
    int64_t hash,
    bool confirmed,
    std::optional<bool> encrypted_requests_disabled,
    std::optional<bool> call_requests_disabled) {
    api::account_changeAuthorizationSettings req;
    req.confirmed = confirmed;
    req.hash = hash;
    req.encrypted_requests_disabled = encrypted_requests_disabled;
    req.call_requests_disabled = call_requests_disabled;
    co_return co_await api().account().changeAuthorizationSettings(req);
}

awaitable<std::shared_ptr<api::Iaccount_SavedRingtones>> TelegramClient::get_saved_ringtones(
    int64_t hash) {
    api::account_getSavedRingtones req;
    req.hash = hash;
    co_return co_await api().account().getSavedRingtones(req);
}

awaitable<std::shared_ptr<api::Iaccount_SavedRingtone>> TelegramClient::save_ringtone(
    const std::shared_ptr<api::IDocument>& doc, bool unsave) {
    api::account_saveRingtone req;
    req.id = make_input_document(doc, "save_ringtone");
    req.unsave = unsave;
    co_return co_await api().account().saveRingtone(req);
}

awaitable<std::shared_ptr<api::IDocument>> TelegramClient::upload_ringtone(
    const std::string& file_path, const std::string& file_name, const std::string& mime_type) {
    api::account_uploadRingtone req;
    req.file = co_await upload_file(file_path);
    req.file_name = file_name;
    req.mime_type = mime_type;
    co_return co_await api().account().uploadRingtone(req);
}

awaitable<bool> TelegramClient::update_account_emoji_status(
    std::shared_ptr<api::IEmojiStatus> emoji_status) {
    api::account_updateEmojiStatus req;
    req.emoji_status = std::move(emoji_status);
    co_return co_await api().account().updateEmojiStatus(req);
}

awaitable<std::shared_ptr<api::Iaccount_EmojiStatuses>>
TelegramClient::get_default_emoji_statuses(int64_t hash) {
    api::account_getDefaultEmojiStatuses req;
    req.hash = hash;
    co_return co_await api().account().getDefaultEmojiStatuses(req);
}

awaitable<std::shared_ptr<api::Iaccount_EmojiStatuses>>
TelegramClient::get_recent_emoji_statuses(int64_t hash) {
    api::account_getRecentEmojiStatuses req;
    req.hash = hash;
    co_return co_await api().account().getRecentEmojiStatuses(req);
}

awaitable<bool> TelegramClient::clear_recent_emoji_statuses() {
    api::account_clearRecentEmojiStatuses req;
    co_return co_await api().account().clearRecentEmojiStatuses(req);
}

awaitable<bool> TelegramClient::reorder_account_usernames(
    const std::vector<std::string>& order) {
    api::account_reorderUsernames req;
    req.order = order;
    co_return co_await api().account().reorderUsernames(req);
}

awaitable<bool> TelegramClient::toggle_account_username(const std::string& username, bool active) {
    api::account_toggleUsername req;
    req.username = username;
    req.active = active;
    co_return co_await api().account().toggleUsername(req);
}

awaitable<std::shared_ptr<api::IEmojiList>> TelegramClient::get_default_profile_photo_emojis(
    int64_t hash) {
    api::account_getDefaultProfilePhotoEmojis req;
    req.hash = hash;
    co_return co_await api().account().getDefaultProfilePhotoEmojis(req);
}

awaitable<std::shared_ptr<api::IEmojiList>> TelegramClient::get_default_group_photo_emojis(
    int64_t hash) {
    api::account_getDefaultGroupPhotoEmojis req;
    req.hash = hash;
    co_return co_await api().account().getDefaultGroupPhotoEmojis(req);
}

awaitable<std::shared_ptr<api::Iaccount_AutoSaveSettings>>
TelegramClient::get_auto_save_settings() {
    api::account_getAutoSaveSettings req;
    co_return co_await api().account().getAutoSaveSettings(req);
}

awaitable<bool> TelegramClient::save_auto_save_settings(
    std::shared_ptr<api::IAutoSaveSettings> settings,
    bool users,
    bool chats,
    bool broadcasts,
    const std::optional<std::string>& peer) {
    api::account_saveAutoSaveSettings req;
    req.users = users;
    req.chats = chats;
    req.broadcasts = broadcasts;
    if (peer.has_value() && !peer->empty()) {
        req.peer = co_await resolve_peer_async(*peer);
    }
    req.settings = std::move(settings);
    co_return co_await api().account().saveAutoSaveSettings(req);
}

awaitable<bool> TelegramClient::delete_auto_save_exceptions() {
    api::account_deleteAutoSaveExceptions req;
    co_return co_await api().account().deleteAutoSaveExceptions(req);
}

awaitable<bool> TelegramClient::invalidate_sign_in_codes(const std::vector<std::string>& codes) {
    api::account_invalidateSignInCodes req;
    req.codes = codes;
    co_return co_await api().account().invalidateSignInCodes(req);
}

awaitable<bool> TelegramClient::update_account_color(
    std::shared_ptr<api::IPeerColor> color, bool for_profile) {
    api::account_updateColor req;
    req.for_profile = for_profile;
    if (color) req.color = std::move(color);
    co_return co_await api().account().updateColor(req);
}

awaitable<std::shared_ptr<api::IEmojiList>> TelegramClient::get_default_background_emojis(
    int64_t hash) {
    api::account_getDefaultBackgroundEmojis req;
    req.hash = hash;
    co_return co_await api().account().getDefaultBackgroundEmojis(req);
}

awaitable<std::shared_ptr<api::Iaccount_EmojiStatuses>>
TelegramClient::get_channel_default_emoji_statuses(int64_t hash) {
    api::account_getChannelDefaultEmojiStatuses req;
    req.hash = hash;
    co_return co_await api().account().getChannelDefaultEmojiStatuses(req);
}

awaitable<std::shared_ptr<api::IEmojiList>> TelegramClient::get_channel_restricted_status_emojis(
    int64_t hash) {
    api::account_getChannelRestrictedStatusEmojis req;
    req.hash = hash;
    co_return co_await api().account().getChannelRestrictedStatusEmojis(req);
}

awaitable<bool> TelegramClient::update_business_work_hours(
    std::shared_ptr<api::IBusinessWorkHours> business_work_hours) {
    api::account_updateBusinessWorkHours req;
    if (business_work_hours) req.business_work_hours = std::move(business_work_hours);
    co_return co_await api().account().updateBusinessWorkHours(req);
}

awaitable<bool> TelegramClient::update_business_location(
    std::optional<double> lat,
    std::optional<double> lng,
    std::optional<int32_t> accuracy_radius,
    const std::optional<std::string>& address) {
    api::account_updateBusinessLocation req;
    if (lat.has_value() && lng.has_value()) {
        auto geo = std::make_shared<api::inputGeoPoint>();
        geo->lat = *lat;
        geo->long_ = *lng;
        geo->accuracy_radius = accuracy_radius;
        req.geo_point = std::move(geo);
    }
    req.address = address;
    co_return co_await api().account().updateBusinessLocation(req);
}

awaitable<bool> TelegramClient::update_business_greeting_message(
    std::shared_ptr<api::IInputBusinessGreetingMessage> message) {
    api::account_updateBusinessGreetingMessage req;
    if (message) req.message = std::move(message);
    co_return co_await api().account().updateBusinessGreetingMessage(req);
}

awaitable<bool> TelegramClient::update_business_away_message(
    std::shared_ptr<api::IInputBusinessAwayMessage> message) {
    api::account_updateBusinessAwayMessage req;
    if (message) req.message = std::move(message);
    co_return co_await api().account().updateBusinessAwayMessage(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::update_connected_bot(
    const std::string& bot_peer,
    std::shared_ptr<api::IInputBusinessBotRecipients> recipients,
    std::shared_ptr<api::IBusinessBotRights> rights,
    bool deleted) {
    api::account_updateConnectedBot req;
    req.deleted = deleted;
    if (rights) req.rights = std::move(rights);
    req.bot = co_await resolve_input_user_async(bot_peer, "update_connected_bot");
    req.recipients = std::move(recipients);
    co_return co_await api().account().updateConnectedBot(req);
}

awaitable<std::shared_ptr<api::Iaccount_ConnectedBots>> TelegramClient::get_connected_bots() {
    api::account_getConnectedBots req;
    co_return co_await api().account().getConnectedBots(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::get_bot_business_connection(
    const std::string& connection_id) {
    api::account_getBotBusinessConnection req;
    req.connection_id = connection_id;
    co_return co_await api().account().getBotBusinessConnection(req);
}

awaitable<bool> TelegramClient::update_business_intro(
    std::shared_ptr<api::IInputBusinessIntro> intro) {
    api::account_updateBusinessIntro req;
    if (intro) req.intro = std::move(intro);
    co_return co_await api().account().updateBusinessIntro(req);
}

awaitable<bool> TelegramClient::toggle_connected_bot_paused(const std::string& peer, bool paused) {
    api::account_toggleConnectedBotPaused req;
    req.peer = co_await resolve_peer_async(peer);
    req.paused = paused;
    co_return co_await api().account().toggleConnectedBotPaused(req);
}

awaitable<bool> TelegramClient::disable_peer_connected_bot(const std::string& peer) {
    api::account_disablePeerConnectedBot req;
    req.peer = co_await resolve_peer_async(peer);
    co_return co_await api().account().disablePeerConnectedBot(req);
}

awaitable<std::shared_ptr<api::IBusinessChatLink>> TelegramClient::create_business_chat_link(
    std::shared_ptr<api::IInputBusinessChatLink> link) {
    api::account_createBusinessChatLink req;
    req.link = std::move(link);
    co_return co_await api().account().createBusinessChatLink(req);
}

awaitable<std::shared_ptr<api::IBusinessChatLink>> TelegramClient::edit_business_chat_link(
    const std::string& slug, std::shared_ptr<api::IInputBusinessChatLink> link) {
    api::account_editBusinessChatLink req;
    req.slug = slug;
    req.link = std::move(link);
    co_return co_await api().account().editBusinessChatLink(req);
}

awaitable<bool> TelegramClient::delete_business_chat_link(const std::string& slug) {
    api::account_deleteBusinessChatLink req;
    req.slug = slug;
    co_return co_await api().account().deleteBusinessChatLink(req);
}

awaitable<std::shared_ptr<api::Iaccount_BusinessChatLinks>>
TelegramClient::get_business_chat_links() {
    api::account_getBusinessChatLinks req;
    co_return co_await api().account().getBusinessChatLinks(req);
}

awaitable<std::shared_ptr<api::Iaccount_ResolvedBusinessChatLinks>>
TelegramClient::resolve_business_chat_link(const std::string& slug) {
    api::account_resolveBusinessChatLink req;
    req.slug = slug;
    co_return co_await api().account().resolveBusinessChatLink(req);
}

awaitable<bool> TelegramClient::update_personal_channel(const std::string& channel_peer) {
    api::account_updatePersonalChannel req;
    req.channel = co_await resolve_input_channel_async(channel_peer, "update_personal_channel");
    co_return co_await api().account().updatePersonalChannel(req);
}

awaitable<bool> TelegramClient::toggle_sponsored_messages(bool enabled) {
    api::account_toggleSponsoredMessages req;
    req.enabled = enabled;
    co_return co_await api().account().toggleSponsoredMessages(req);
}

awaitable<std::shared_ptr<api::IReactionsNotifySettings>>
TelegramClient::get_reactions_notify_settings() {
    api::account_getReactionsNotifySettings req;
    co_return co_await api().account().getReactionsNotifySettings(req);
}

awaitable<std::shared_ptr<api::IReactionsNotifySettings>>
TelegramClient::set_reactions_notify_settings(
    std::shared_ptr<api::IReactionsNotifySettings> settings) {
    api::account_setReactionsNotifySettings req;
    req.settings = std::move(settings);
    co_return co_await api().account().setReactionsNotifySettings(req);
}

awaitable<std::shared_ptr<api::Iaccount_EmojiStatuses>>
TelegramClient::get_collectible_emoji_statuses(int64_t hash) {
    api::account_getCollectibleEmojiStatuses req;
    req.hash = hash;
    co_return co_await api().account().getCollectibleEmojiStatuses(req);
}

awaitable<std::shared_ptr<api::Iaccount_PaidMessagesRevenue>>
TelegramClient::get_paid_messages_revenue(
    const std::string& user_peer, const std::optional<std::string>& parent_peer) {
    api::account_getPaidMessagesRevenue req;
    if (parent_peer.has_value() && !parent_peer->empty()) {
        req.parent_peer = co_await resolve_peer_async(*parent_peer);
    }
    req.user_id = co_await resolve_input_user_async(user_peer, "get_paid_messages_revenue");
    co_return co_await api().account().getPaidMessagesRevenue(req);
}

awaitable<bool> TelegramClient::toggle_no_paid_messages_exception(
    const std::string& user_peer,
    bool refund_charged,
    bool require_payment,
    const std::optional<std::string>& parent_peer) {
    api::account_toggleNoPaidMessagesException req;
    req.refund_charged = refund_charged;
    req.require_payment = require_payment;
    if (parent_peer.has_value() && !parent_peer->empty()) {
        req.parent_peer = co_await resolve_peer_async(*parent_peer);
    }
    req.user_id = co_await resolve_input_user_async(
        user_peer, "toggle_no_paid_messages_exception");
    co_return co_await api().account().toggleNoPaidMessagesException(req);
}

awaitable<bool> TelegramClient::set_account_main_profile_tab(
    std::shared_ptr<api::IProfileTab> tab) {
    api::account_setMainProfileTab req;
    req.tab = std::move(tab);
    co_return co_await api().account().setMainProfileTab(req);
}

awaitable<bool> TelegramClient::save_account_music(
    const std::shared_ptr<api::IDocument>& doc,
    bool unsave,
    const std::shared_ptr<api::IDocument>& after_doc) {
    api::account_saveMusic req;
    req.unsave = unsave;
    req.id = make_input_document(doc, "save_account_music");
    if (after_doc) req.after_id = make_input_document(after_doc, "save_account_music");
    co_return co_await api().account().saveMusic(req);
}

awaitable<std::shared_ptr<api::Iaccount_SavedMusicIds>> TelegramClient::get_saved_music_ids(
    int64_t hash) {
    api::account_getSavedMusicIds req;
    req.hash = hash;
    co_return co_await api().account().getSavedMusicIds(req);
}

awaitable<std::shared_ptr<api::Iaccount_ChatThemes>> TelegramClient::get_unique_gift_chat_themes(
    const std::string& offset, int32_t limit, int64_t hash) {
    api::account_getUniqueGiftChatThemes req;
    req.offset = offset;
    req.limit = limit;
    req.hash = hash;
    co_return co_await api().account().getUniqueGiftChatThemes(req);
}

awaitable<std::shared_ptr<api::Iaccount_PasskeyRegistrationOptions>>
TelegramClient::init_passkey_registration() {
    api::account_initPasskeyRegistration req;
    co_return co_await api().account().initPasskeyRegistration(req);
}

awaitable<std::shared_ptr<api::IPasskey>> TelegramClient::register_passkey(
    std::shared_ptr<api::IInputPasskeyCredential> credential) {
    api::account_registerPasskey req;
    req.credential = std::move(credential);
    co_return co_await api().account().registerPasskey(req);
}

awaitable<std::shared_ptr<api::Iaccount_Passkeys>> TelegramClient::get_passkeys() {
    api::account_getPasskeys req;
    co_return co_await api().account().getPasskeys(req);
}

awaitable<bool> TelegramClient::delete_passkey(const std::string& id) {
    api::account_deletePasskey req;
    req.id = id;
    co_return co_await api().account().deletePasskey(req);
}

awaitable<bool> TelegramClient::confirm_bot_connection(const std::string& bot_peer) {
    api::account_confirmBotConnection req;
    req.bot_id = co_await resolve_input_user_async(bot_peer, "confirm_bot_connection");
    co_return co_await api().account().confirmBotConnection(req);
}

awaitable<std::shared_ptr<api::Iaccount_WebBrowserSettings>>
TelegramClient::get_web_browser_settings(int64_t hash) {
    api::account_getWebBrowserSettings req;
    req.hash = hash;
    co_return co_await api().account().getWebBrowserSettings(req);
}

awaitable<std::shared_ptr<api::Iaccount_WebBrowserSettings>>
TelegramClient::update_web_browser_settings(bool open_external_browser, bool display_close_button) {
    api::account_updateWebBrowserSettings req;
    req.open_external_browser = open_external_browser;
    req.display_close_button = display_close_button;
    co_return co_await api().account().updateWebBrowserSettings(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::toggle_web_browser_settings_exception(
    const std::string& url,
    bool delete_exception,
    std::optional<bool> open_external_browser) {
    api::account_toggleWebBrowserSettingsException req;
    req.delete_ = delete_exception;
    req.open_external_browser = open_external_browser;
    req.url = url;
    co_return co_await api().account().toggleWebBrowserSettingsException(req);
}

awaitable<std::shared_ptr<api::Iaccount_WebBrowserSettings>>
TelegramClient::delete_web_browser_settings_exceptions() {
    api::account_deleteWebBrowserSettingsExceptions req;
    co_return co_await api().account().deleteWebBrowserSettingsExceptions(req);
}

awaitable<std::shared_ptr<api::Iauth_SentCode>> TelegramClient::request_sim_bind(
    std::shared_ptr<api::ICodeSettings> settings) {
    api::account_requestSimBind req;
    req.settings = make_code_settings_or_default(std::move(settings));
    co_return co_await api().account().requestSimBind(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::confirm_sim_bind(
    const std::string& phone_code_hash,
    const std::string& phone_code,
    std::shared_ptr<api::IInputSimInfo> sim) {
    api::account_confirmSimBind req;
    req.phone_code_hash = phone_code_hash;
    req.phone_code = phone_code;
    if (sim) req.sim = std::move(sim);
    co_return co_await api().account().confirmSimBind(req);
}

awaitable<std::shared_ptr<api::Iaccount_SimBindChallenge>>
TelegramClient::request_sim_bind_outbound() {
    api::account_requestSimBindOutbound req;
    co_return co_await api().account().requestSimBindOutbound(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::confirm_sim_bind_outbound(
    const std::string& token) {
    api::account_confirmSimBindOutbound req;
    req.token = token;
    co_return co_await api().account().confirmSimBindOutbound(req);
}

awaitable<std::shared_ptr<api::IUpdates>> TelegramClient::report_sim_bind_diagnostics(
    const std::vector<std::shared_ptr<api::IInputSimBindDiagnosticEvent>>& events) {
    api::account_reportSimBindDiagnostics req;
    req.events = events;
    co_return co_await api().account().reportSimBindDiagnostics(req);
}

} // namespace auragram
