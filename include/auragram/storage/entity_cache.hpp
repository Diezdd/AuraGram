#pragma once

#include <sqlite3.h>
#include <string>
#include <optional>
#include <stdexcept>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace auragram {
namespace storage {

enum class EntityType : int {
    USER = 0,
    CHAT = 1,
    CHANNEL = 2,
    UNKNOWN = -1
};

inline const char* entity_type_to_string(EntityType type) {
    switch (type) {
        case EntityType::USER: return "user";
        case EntityType::CHAT: return "chat";
        case EntityType::CHANNEL: return "channel";
        default: return "unknown";
    }
}

struct EntityInfo {
    int64_t peer_id = 0;
    int64_t access_hash = 0;
    std::string username;
    EntityType type = EntityType::USER;
};

class EntityCache {
public:
    // 1. Construct by path (default "session.sqlite")
    explicit EntityCache(const std::string& db_path = "session.sqlite")
        : owns_db_(true) {
        if (sqlite3_open(db_path.c_str(), &db_) != SQLITE_OK) {
            std::string err = db_ ? sqlite3_errmsg(db_) : "Failed to open entity cache database";
            if (db_) {
                sqlite3_close(db_);
                db_ = nullptr;
            }
            throw std::runtime_error("Failed to open entity cache database: " + err);
        }
        setup_connection();
        init_db();
    }

    // 2. Wrap existing sqlite3 connection handle (non-owning by default)
    explicit EntityCache(sqlite3* existing_db, bool owns_db = false)
        : db_(existing_db), owns_db_(owns_db) {
        if (!db_) {
            throw std::invalid_argument("Database pointer cannot be null");
        }
        setup_connection();
        init_db();
    }

    ~EntityCache() {
        close();
    }

    // Move operations
    EntityCache(EntityCache&& other) noexcept {
        std::lock_guard<std::mutex> lock(other.mutex_);
        db_ = other.db_;
        owns_db_ = other.owns_db_;
        other.db_ = nullptr;
        other.owns_db_ = false;
    }

    EntityCache& operator=(EntityCache&& other) noexcept {
        if (this != &other) {
            std::scoped_lock lock(mutex_, other.mutex_);
            close();
            db_ = other.db_;
            owns_db_ = other.owns_db_;
            other.db_ = nullptr;
            other.owns_db_ = false;
        }
        return *this;
    }

    // Delete copy operations (sqlite3 handle cannot be trivially copied)
    EntityCache(const EntityCache&) = delete;
    EntityCache& operator=(const EntityCache&) = delete;

    // cache_user
    void cache_user(int64_t user_id, int64_t access_hash, const std::string& username = "") {
        insert_entity(user_id, access_hash, username, EntityType::USER);
    }

    // cache_chat
    void cache_chat(int64_t chat_id, int64_t access_hash = 0, const std::string& username = "") {
        insert_entity(chat_id, access_hash, username, EntityType::CHAT);
    }

    void cache_chat(int64_t chat_id, const std::string& username) {
        insert_entity(chat_id, 0, username, EntityType::CHAT);
    }

    // cache_channel
    void cache_channel(int64_t channel_id, int64_t access_hash, const std::string& username = "") {
        insert_entity(channel_id, access_hash, username, EntityType::CHANNEL);
    }

    // generic cache_entity
    void cache_entity(int64_t peer_id, int64_t access_hash, const std::string& username = "", EntityType type = EntityType::USER) {
        insert_entity(peer_id, access_hash, username, type);
    }

    // get_access_hash
    std::optional<int64_t> get_access_hash(int64_t id) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (auto it = mem_cache_.find(id); it != mem_cache_.end()) {
            return it->second.access_hash;
        }
        if (!db_) return std::nullopt;

        const char* sql = "SELECT access_hash FROM entities WHERE peer_id = ? ORDER BY rowid DESC LIMIT 1;";
        Statement stmt;
        if (sqlite3_prepare_v2(db_, sql, -1, stmt.ptr(), nullptr) != SQLITE_OK) {
            return std::nullopt;
        }

        sqlite3_bind_int64(stmt.get(), 1, id);

        if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            return sqlite3_column_int64(stmt.get(), 0);
        }
        return std::nullopt;
    }

    std::optional<int64_t> get_access_hash(int64_t id, EntityType type) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!db_) return std::nullopt;

        const char* sql = "SELECT access_hash FROM entities WHERE peer_id = ? AND type = ? LIMIT 1;";
        Statement stmt;
        if (sqlite3_prepare_v2(db_, sql, -1, stmt.ptr(), nullptr) != SQLITE_OK) {
            return std::nullopt;
        }

        sqlite3_bind_int64(stmt.get(), 1, id);
        sqlite3_bind_int(stmt.get(), 2, static_cast<int>(type));

        if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            return sqlite3_column_int64(stmt.get(), 0);
        }
        return std::nullopt;
    }

    // resolve_username
    std::optional<int64_t> resolve_username(const std::string& username) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!db_) return std::nullopt;

        std::string clean = normalize_username(username);
        if (clean.empty()) return std::nullopt;

        std::string with_at = "@" + clean;

        const char* sql = "SELECT peer_id FROM entities WHERE username = ? COLLATE NOCASE OR username = ? COLLATE NOCASE ORDER BY rowid DESC LIMIT 1;";
        Statement stmt;
        if (sqlite3_prepare_v2(db_, sql, -1, stmt.ptr(), nullptr) != SQLITE_OK) {
            return std::nullopt;
        }

        sqlite3_bind_text(stmt.get(), 1, clean.data(), static_cast<int>(clean.size()), SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt.get(), 2, with_at.data(), static_cast<int>(with_at.size()), SQLITE_TRANSIENT);

        if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            return sqlite3_column_int64(stmt.get(), 0);
        }
        return std::nullopt;
    }

    // get_entity
    std::optional<EntityInfo> get_entity(int64_t peer_id) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!db_) return std::nullopt;

        const char* sql = "SELECT peer_id, access_hash, username, type FROM entities WHERE peer_id = ? ORDER BY rowid DESC LIMIT 1;";
        Statement stmt;
        if (sqlite3_prepare_v2(db_, sql, -1, stmt.ptr(), nullptr) != SQLITE_OK) {
            return std::nullopt;
        }

        sqlite3_bind_int64(stmt.get(), 1, peer_id);

        if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            EntityInfo info;
            info.peer_id = sqlite3_column_int64(stmt.get(), 0);
            info.access_hash = sqlite3_column_int64(stmt.get(), 1);
            const unsigned char* u = sqlite3_column_text(stmt.get(), 2);
            const int ulen = sqlite3_column_bytes(stmt.get(), 2);
            if (u && ulen > 0) {
                info.username.assign(reinterpret_cast<const char*>(u), static_cast<size_t>(ulen));
            }
            info.type = static_cast<EntityType>(sqlite3_column_int(stmt.get(), 3));
            return info;
        }
        return std::nullopt;
    }

    // get_entity_by_username
    std::optional<EntityInfo> get_entity_by_username(const std::string& username) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!db_) return std::nullopt;

        std::string clean = normalize_username(username);
        if (clean.empty()) return std::nullopt;

        std::string with_at = "@" + clean;

        const char* sql = "SELECT peer_id, access_hash, username, type FROM entities WHERE username = ? COLLATE NOCASE OR username = ? COLLATE NOCASE ORDER BY rowid DESC LIMIT 1;";
        Statement stmt;
        if (sqlite3_prepare_v2(db_, sql, -1, stmt.ptr(), nullptr) != SQLITE_OK) {
            return std::nullopt;
        }

        sqlite3_bind_text(stmt.get(), 1, clean.data(), static_cast<int>(clean.size()), SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt.get(), 2, with_at.data(), static_cast<int>(with_at.size()), SQLITE_TRANSIENT);

        if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            EntityInfo info;
            info.peer_id = sqlite3_column_int64(stmt.get(), 0);
            info.access_hash = sqlite3_column_int64(stmt.get(), 1);
            const unsigned char* u = sqlite3_column_text(stmt.get(), 2);
            const int ulen = sqlite3_column_bytes(stmt.get(), 2);
            if (u && ulen > 0) {
                info.username.assign(reinterpret_cast<const char*>(u), static_cast<size_t>(ulen));
            }
            info.type = static_cast<EntityType>(sqlite3_column_int(stmt.get(), 3));
            return info;
        }
        return std::nullopt;
    }

    // get_type
    std::optional<EntityType> get_type(int64_t id) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!db_) return std::nullopt;

        const char* sql = "SELECT type FROM entities WHERE peer_id = ? ORDER BY rowid DESC LIMIT 1;";
        Statement stmt;
        if (sqlite3_prepare_v2(db_, sql, -1, stmt.ptr(), nullptr) != SQLITE_OK) {
            return std::nullopt;
        }

        sqlite3_bind_int64(stmt.get(), 1, id);

        if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            return static_cast<EntityType>(sqlite3_column_int(stmt.get(), 0));
        }
        return std::nullopt;
    }

    // remove_entity
    bool remove_entity(int64_t peer_id) {
        std::lock_guard<std::mutex> lock(mutex_);
        mem_cache_.erase(peer_id);
        if (!db_) return false;

        const char* sql = "DELETE FROM entities WHERE peer_id = ?;";
        Statement stmt;
        if (sqlite3_prepare_v2(db_, sql, -1, stmt.ptr(), nullptr) != SQLITE_OK) {
            return false;
        }

        sqlite3_bind_int64(stmt.get(), 1, peer_id);
        sqlite3_step(stmt.get());
        return sqlite3_changes(db_) > 0;
    }

    // clear all cached entities
    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        mem_cache_.clear();
        if (!db_) return;

        char* err = nullptr;
        sqlite3_exec(db_, "DELETE FROM entities;", nullptr, nullptr, &err);
        if (err) sqlite3_free(err);
    }

    // count
    size_t count() const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!db_) return 0;

        const char* sql = "SELECT COUNT(*) FROM entities;";
        Statement stmt;
        if (sqlite3_prepare_v2(db_, sql, -1, stmt.ptr(), nullptr) != SQLITE_OK) {
            return 0;
        }

        if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            return static_cast<size_t>(sqlite3_column_int64(stmt.get(), 0));
        }
        return 0;
    }

    // exists
    bool exists(int64_t peer_id) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!db_) return false;

        const char* sql = "SELECT 1 FROM entities WHERE peer_id = ? LIMIT 1;";
        Statement stmt;
        if (sqlite3_prepare_v2(db_, sql, -1, stmt.ptr(), nullptr) != SQLITE_OK) {
            return false;
        }

        sqlite3_bind_int64(stmt.get(), 1, peer_id);
        return sqlite3_step(stmt.get()) == SQLITE_ROW;
    }

    // Database handle accessor
    sqlite3* get_db() const { return db_; }

    /**
     * Begins a nested SQLite transaction batch for bulk entity writes.
     */
    void begin_batch() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (db_ && batch_depth_++ == 0) {
            sqlite3_exec(db_, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr);
        }
    }

    /**
     * Commits the active SQLite transaction when the outermost batch ends.
     */
    void end_batch() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (db_ && batch_depth_ > 0 && --batch_depth_ == 0) {
            sqlite3_exec(db_, "COMMIT;", nullptr, nullptr, nullptr);
        }
    }

    /**
     * RAII guard that pairs begin_batch() and end_batch() across a scope.
     */
    struct BatchGuard {
        EntityCache& cache;
        explicit BatchGuard(EntityCache& c) : cache(c) { cache.begin_batch(); }
        ~BatchGuard() { cache.end_batch(); }
        BatchGuard(const BatchGuard&) = delete;
        BatchGuard& operator=(const BatchGuard&) = delete;
    };

    static std::string normalize_username(std::string u) {
        while (!u.empty() && (u.front() == '@' || u.front() == ' ')) {
            u.erase(0, 1);
        }
        while (!u.empty() && u.back() == ' ') {
            u.pop_back();
        }
        return u;
    }

private:
    struct Statement {
        sqlite3_stmt* stmt = nullptr;
        Statement() = default;
        ~Statement() {
            if (stmt) {
                sqlite3_finalize(stmt);
            }
        }
        Statement(const Statement&) = delete;
        Statement& operator=(const Statement&) = delete;
        Statement(Statement&& other) noexcept : stmt(other.stmt) {
            other.stmt = nullptr;
        }
        Statement& operator=(Statement&& other) noexcept {
            if (this != &other) {
                if (stmt) sqlite3_finalize(stmt);
                stmt = other.stmt;
                other.stmt = nullptr;
            }
            return *this;
        }
        sqlite3_stmt* get() const { return stmt; }
        sqlite3_stmt** ptr() { return &stmt; }
    };

    sqlite3* db_ = nullptr;
    bool owns_db_ = false;
    mutable std::mutex mutex_;
    mutable std::unordered_map<int64_t, EntityInfo> mem_cache_;
    sqlite3_stmt* upsert_stmt_ = nullptr;
    int batch_depth_ = 0;

    void setup_connection() {
        if (!db_) return;
        sqlite3_busy_timeout(db_, 5000);
        sqlite3_exec(db_, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr);
        sqlite3_exec(db_, "PRAGMA synchronous=NORMAL;", nullptr, nullptr, nullptr);
    }

    void init_db() {
        if (!db_) return;
        const char* sql =
            "CREATE TABLE IF NOT EXISTS entities ("
            "peer_id INTEGER NOT NULL, "
            "access_hash INTEGER NOT NULL, "
            "username TEXT COLLATE NOCASE, "
            "type INTEGER NOT NULL, "
            "PRIMARY KEY (peer_id, type)"
            "); "
            "CREATE INDEX IF NOT EXISTS idx_entities_username ON entities (username COLLATE NOCASE);";

        char* err_msg = nullptr;
        if (sqlite3_exec(db_, sql, nullptr, nullptr, &err_msg) != SQLITE_OK) {
            std::string err = err_msg ? err_msg : "Unknown error";
            if (err_msg) sqlite3_free(err_msg);
            throw std::runtime_error("Failed to initialize entity cache table: " + err);
        }
    }

    void close() {
        if (upsert_stmt_) {
            sqlite3_finalize(upsert_stmt_);
            upsert_stmt_ = nullptr;
        }
        if (db_ && owns_db_) {
            sqlite3_close(db_);
        }
        db_ = nullptr;
        owns_db_ = false;
    }

    void close_dummy_removed_marker() = delete;

    void insert_entity(int64_t peer_id, int64_t access_hash, const std::string& username, EntityType type) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!db_) return;

        std::string clean_username = normalize_username(username);
        if (auto it = mem_cache_.find(peer_id); it != mem_cache_.end()) {
            const bool same_type = (it->second.type == type);
            const bool same_hash = (access_hash == 0 || it->second.access_hash == access_hash);
            const bool same_user = (clean_username.empty() || it->second.username == clean_username);
            if (same_type && same_hash && same_user) {
                return;
            }
        }
        auto& entry = mem_cache_[peer_id];
        entry.peer_id = peer_id;
        entry.type = type;
        if (access_hash != 0 || entry.access_hash == 0) entry.access_hash = access_hash;
        if (!clean_username.empty()) entry.username = clean_username;

        // Ensure stale owners of the same username do not shadow the latest owner
        if (!clean_username.empty()) {
            const char* clear_sql =
                "UPDATE entities SET username = NULL "
                "WHERE username = ? COLLATE NOCASE AND NOT (peer_id = ? AND type = ?);";
            Statement clear_stmt;
            if (sqlite3_prepare_v2(db_, clear_sql, -1, clear_stmt.ptr(), nullptr) == SQLITE_OK) {
                sqlite3_bind_text(clear_stmt.get(), 1, clean_username.data(),
                                  static_cast<int>(clean_username.size()), SQLITE_TRANSIENT);
                sqlite3_bind_int64(clear_stmt.get(), 2, peer_id);
                sqlite3_bind_int(clear_stmt.get(), 3, static_cast<int>(type));
                sqlite3_step(clear_stmt.get());
            }
        }

        if (!upsert_stmt_) {
            const char* sql =
                "INSERT INTO entities (peer_id, access_hash, username, type) "
                "VALUES (?, ?, ?, ?) "
                "ON CONFLICT(peer_id, type) DO UPDATE SET "
                "access_hash = CASE WHEN excluded.access_hash != 0 THEN excluded.access_hash ELSE entities.access_hash END, "
                "username = CASE WHEN excluded.username IS NOT NULL AND excluded.username != '' THEN excluded.username ELSE entities.username END;";
            if (sqlite3_prepare_v2(db_, sql, -1, &upsert_stmt_, nullptr) != SQLITE_OK) {
                return;
            }
        } else {
            sqlite3_reset(upsert_stmt_);
            sqlite3_clear_bindings(upsert_stmt_);
        }

        sqlite3_bind_int64(upsert_stmt_, 1, peer_id);
        sqlite3_bind_int64(upsert_stmt_, 2, access_hash);
        if (clean_username.empty()) {
            sqlite3_bind_null(upsert_stmt_, 3);
        } else {
            sqlite3_bind_text(upsert_stmt_, 3, clean_username.data(),
                              static_cast<int>(clean_username.size()), SQLITE_TRANSIENT);
        }
        sqlite3_bind_int(upsert_stmt_, 4, static_cast<int>(type));

        sqlite3_step(upsert_stmt_);
    }
};

} // namespace storage

using storage::EntityCache;

} // namespace auragram
