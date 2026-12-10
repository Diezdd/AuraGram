#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>

#include <boost/asio/awaitable.hpp>

#include "auragram/client.hpp"

namespace auragram::bot {

/**
 * Composite lookup key scoping wizard/FSM state to a (chat, user) pair.
 */
struct StateKey {
    int64_t chat_id = 0;
    int64_t user_id = 0;

    bool operator==(const StateKey&) const = default;
    auto operator<=>(const StateKey&) const = default;
};

/**
 * Thread-safe in-memory state store for multi-step bot flows and wizards.
 *
 * Optionally tracks an anchor message ID (such as the latest inline prompt)
 * and a TTL so abandoned sessions expire cleanly.
 */
template <typename State>
class StateStore {
public:
    struct SessionEntry {
        State state{};
        std::optional<int32_t> anchor_msg_id = std::nullopt;
        std::chrono::steady_clock::time_point updated_at{};
    };

    explicit StateStore(std::chrono::seconds ttl = std::chrono::seconds{0})
        : ttl_(ttl) {}

    /**
     * Configures inactivity expiration (zero disables expiration).
     */
    void set_ttl(std::chrono::seconds ttl) {
        std::lock_guard<std::mutex> lk(mu_);
        ttl_ = ttl;
    }

    /**
     * Inserts or replaces state for key, preserving any existing anchor if nullopt is passed
     * unless replace_anchor is true.
     */
    void set(StateKey key,
             State state,
             std::optional<int32_t> anchor_msg_id = std::nullopt,
             bool replace_anchor = false) {
        std::lock_guard<std::mutex> lk(mu_);
        const auto now = std::chrono::steady_clock::now();
        auto it = entries_.find(key);
        if (it == entries_.end() || is_expired_locked(it->second, now)) {
            entries_[key] = SessionEntry{std::move(state), anchor_msg_id, now};
            return;
        }
        it->second.state = std::move(state);
        if (replace_anchor || anchor_msg_id.has_value()) {
            it->second.anchor_msg_id = anchor_msg_id;
        }
        it->second.updated_at = now;
    }

    void set(int64_t chat_id,
             int64_t user_id,
             State state,
             std::optional<int32_t> anchor_msg_id = std::nullopt,
             bool replace_anchor = false) {
        set(StateKey{chat_id, user_id}, std::move(state), anchor_msg_id, replace_anchor);
    }

    /**
     * Updates the tracked inline anchor message ID for an existing session.
     */
    void set_anchor(StateKey key, int32_t msg_id) {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = entries_.find(key);
        if (it != entries_.end()) {
            it->second.anchor_msg_id = msg_id;
            it->second.updated_at = std::chrono::steady_clock::now();
        }
    }

    /**
     * Returns and clears the stored anchor message ID without removing the state.
     */
    std::optional<int32_t> take_anchor(StateKey key) {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = entries_.find(key);
        if (it == entries_.end() || is_expired_locked(it->second, std::chrono::steady_clock::now())) {
            return std::nullopt;
        }
        auto id = it->second.anchor_msg_id;
        it->second.anchor_msg_id.reset();
        return id;
    }

    std::optional<State> get(StateKey key) const {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = entries_.find(key);
        if (it == entries_.end()) return std::nullopt;
        if (is_expired_locked(it->second, std::chrono::steady_clock::now())) {
            entries_.erase(it);
            return std::nullopt;
        }
        return it->second.state;
    }

    std::optional<State> get(int64_t chat_id, int64_t user_id) const {
        return get(StateKey{chat_id, user_id});
    }

    std::optional<SessionEntry> get_entry(StateKey key) const {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = entries_.find(key);
        if (it == entries_.end()) return std::nullopt;
        if (is_expired_locked(it->second, std::chrono::steady_clock::now())) {
            entries_.erase(it);
            return std::nullopt;
        }
        return it->second;
    }

    bool contains(StateKey key) const {
        return get(key).has_value();
    }

    bool clear(StateKey key) {
        std::lock_guard<std::mutex> lk(mu_);
        return entries_.erase(key) > 0;
    }

    bool clear(int64_t chat_id, int64_t user_id) {
        return clear(StateKey{chat_id, user_id});
    }

    /**
     * Removes all expired sessions and returns how many were pruned.
     */
    size_t prune_expired() {
        std::lock_guard<std::mutex> lk(mu_);
        if (ttl_.count() <= 0) return 0;
        const auto now = std::chrono::steady_clock::now();
        size_t removed = 0;
        for (auto it = entries_.begin(); it != entries_.end();) {
            if (is_expired_locked(it->second, now)) {
                it = entries_.erase(it);
                ++removed;
            } else {
                ++it;
            }
        }
        return removed;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lk(mu_);
        return entries_.size();
    }

    /**
     * Strips inline buttons from the previous anchor message (if any),
     * ignoring benign errors when the message was already deleted or unmodified.
     */
    boost::asio::awaitable<void> clear_anchor_markup(
        TelegramClient& client,
        StateKey key,
        storage::EntityType peer_type = storage::EntityType::USER) {
        const auto anchor = take_anchor(key);
        if (!anchor.has_value() || *anchor <= 0) {
            co_return;
        }
        std::string peer = std::to_string(key.chat_id);
        if (peer_type == storage::EntityType::CHANNEL && key.chat_id > 0) {
            peer = "-100" + peer;
        } else if (peer_type == storage::EntityType::CHAT && key.chat_id > 0) {
            peer = std::to_string(-key.chat_id);
        }
        try {
            co_await client.edit_reply_markup(peer, *anchor, std::nullopt);
        } catch (const std::exception&) {
        }
    }

private:
    bool is_expired_locked(const SessionEntry& e,
                           std::chrono::steady_clock::time_point now) const {
        return ttl_.count() > 0 && (now - e.updated_at) > ttl_;
    }

    mutable std::mutex mu_;
    mutable std::map<StateKey, SessionEntry> entries_;
    std::chrono::seconds ttl_{0};
};

} // namespace auragram::bot
