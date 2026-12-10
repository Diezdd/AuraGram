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

    auto rights = std::make_shared<api::chatAdminRights>();
    rights->change_info = rights_cfg.change_info;
    rights->post_messages = rights_cfg.post_messages;
    rights->edit_messages = rights_cfg.edit_messages;
    rights->delete_messages = rights_cfg.delete_messages;
    rights->ban_users = rights_cfg.ban_users;
    rights->invite_users = rights_cfg.invite_users;
    rights->pin_messages = rights_cfg.pin_messages;
    rights->add_admins = rights_cfg.add_admins;
    rights->anonymous = rights_cfg.anonymous;
    rights->manage_call = rights_cfg.manage_call;
    rights->other = rights_cfg.other;
    rights->manage_topics = rights_cfg.manage_topics;
    rights->post_stories = rights_cfg.post_stories;
    rights->edit_stories = rights_cfg.edit_stories;
    rights->delete_stories = rights_cfg.delete_stories;
    rights->manage_direct_messages = rights_cfg.manage_direct_messages;
    rights->manage_ranks = rights_cfg.manage_ranks;
    rights->manage_linked_peers = rights_cfg.manage_linked_peers;
    rights->manage_welcome_messages = rights_cfg.manage_welcome_messages;

    api::channels_editAdmin req;
    req.channel = std::move(ch);
    req.user_id = std::move(iu);
    req.admin_rights = std::move(rights);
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
    const std::string& peer, const std::string& query, int32_t limit) {
    api::messages_getForumTopics req;
    req.peer = co_await resolve_peer_async(peer);
    if (!query.empty()) req.q = query;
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
    const std::string& channel_peer, bool enabled, bool tabs) {
    auto ch = to_input_channel(co_await resolve_peer_async(channel_peer));
    if (!ch) throw std::runtime_error("toggle_forum: peer is not a channel/supergroup");
    api::channels_toggleForum req;
    req.channel = std::move(ch);
    req.enabled = enabled;
    req.tabs = tabs;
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

} // namespace auragram
