#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "auragram/api/types.hpp"

namespace auragram {

struct ParsedText {
    std::string text;
    std::vector<std::shared_ptr<api::IMessageEntity>> entities;
};

struct SentMessage {
    int32_t message_id = 0;
    int32_t date = 0;
};

/// Returns the number of UTF-16 code units in a UTF-8 string (used by Telegram entity offsets).
inline int32_t utf16_length(std::string_view utf8) {
    int32_t units = 0;
    size_t i = 0;
    const size_t n = utf8.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(utf8[i]);
        uint32_t cp = 0;
        if (c < 0x80) {
            cp = c;
            i += 1;
        } else if ((c >> 5) == 0x6 && i + 1 < n) {
            cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(utf8[i + 1]) & 0x3F);
            i += 2;
        } else if ((c >> 4) == 0xE && i + 2 < n) {
            cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(utf8[i + 2]) & 0x3F);
            i += 3;
        } else if ((c >> 3) == 0x1E && i + 3 < n) {
            cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 12) |
                 ((static_cast<unsigned char>(utf8[i + 2]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(utf8[i + 3]) & 0x3F);
            i += 4;
        } else {
            cp = 0xFFFD;
            i += 1;
        }
        units += (cp >= 0x10000) ? 2 : 1;
    }
    return units;
}

/// Truncates a UTF-8 string to at most `max_bytes` without splitting a multi-byte code point.
inline std::string utf8_truncate(std::string_view text, size_t max_bytes) {
    if (text.size() <= max_bytes) {
        return std::string(text);
    }
    size_t end = max_bytes;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
        --end;
    }
    return std::string(text.substr(0, end));
}

/// Trims trailing whitespace and safely truncates UTF-8 text for `<pre>` / `<code>` blocks.
inline std::string sanitize_pre(std::string_view text, size_t max_bytes = 3800) {
    std::string out = utf8_truncate(text, max_bytes);
    while (!out.empty() && (out.back() == ' ' || out.back() == '\t' ||
                            out.back() == '\r' || out.back() == '\n')) {
        out.pop_back();
    }
    return out;
}

inline std::string escape_html(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

inline std::string decode_html_entity(std::string_view ent) {
    if (ent == "lt") return "<";
    if (ent == "gt") return ">";
    if (ent == "amp") return "&";
    if (ent == "quot") return "\"";
    if (ent == "apos") return "'";
    if (!ent.empty() && ent[0] == '#') {
        uint32_t cp = 0;
        try {
            if (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X')) {
                cp = static_cast<uint32_t>(std::stoul(std::string(ent.substr(2)), nullptr, 16));
            } else {
                cp = static_cast<uint32_t>(std::stoul(std::string(ent.substr(1)), nullptr, 10));
            }
        } catch (...) {
            return "";
        }
        std::string out;
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0x10FFFF) {
            out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
        return out;
    }
    return "";
}

inline std::string decode_html_text(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    size_t i = 0;
    while (i < s.size()) {
        if (s[i] == '&') {
            size_t semi = s.find(';', i + 1);
            if (semi != std::string_view::npos && semi - i <= 12) {
                std::string dec = decode_html_entity(s.substr(i + 1, semi - i - 1));
                if (!dec.empty()) {
                    out += dec;
                    i = semi + 1;
                    continue;
                }
            }
        }
        out.push_back(s[i++]);
    }
    return out;
}

namespace detail {

template <typename Fn>
inline bool visit_entity_span(const std::shared_ptr<api::IMessageEntity>& ent, Fn&& fn) {
    if (auto e = std::dynamic_pointer_cast<api::messageEntityBold>(ent)) { fn(e->offset, e->length, e); return true; }
    if (auto e = std::dynamic_pointer_cast<api::messageEntityItalic>(ent)) { fn(e->offset, e->length, e); return true; }
    if (auto e = std::dynamic_pointer_cast<api::messageEntityUnderline>(ent)) { fn(e->offset, e->length, e); return true; }
    if (auto e = std::dynamic_pointer_cast<api::messageEntityStrike>(ent)) { fn(e->offset, e->length, e); return true; }
    if (auto e = std::dynamic_pointer_cast<api::messageEntityCode>(ent)) { fn(e->offset, e->length, e); return true; }
    if (auto e = std::dynamic_pointer_cast<api::messageEntityPre>(ent)) { fn(e->offset, e->length, e); return true; }
    if (auto e = std::dynamic_pointer_cast<api::messageEntityBlockquote>(ent)) { fn(e->offset, e->length, e); return true; }
    if (auto e = std::dynamic_pointer_cast<api::messageEntitySpoiler>(ent)) { fn(e->offset, e->length, e); return true; }
    if (auto e = std::dynamic_pointer_cast<api::messageEntityTextUrl>(ent)) { fn(e->offset, e->length, e); return true; }
    if (auto e = std::dynamic_pointer_cast<api::messageEntityCustomEmoji>(ent)) { fn(e->offset, e->length, e); return true; }
    return false;
}

inline std::shared_ptr<api::IMessageEntity> clone_entity_with_span(
    const std::shared_ptr<api::IMessageEntity>& ent,
    int32_t new_offset,
    int32_t new_length) {
    std::shared_ptr<api::IMessageEntity> copy;
    visit_entity_span(ent, [&](int32_t, int32_t, const auto& typed) {
        using T = std::decay_t<decltype(*typed)>;
        auto cloned = std::make_shared<T>(*typed);
        cloned->offset = new_offset;
        cloned->length = new_length;
        copy = std::move(cloned);
    });
    return copy;
}

inline void clamp_entities(std::vector<std::shared_ptr<api::IMessageEntity>>& entities, int32_t max_utf16_len) {
    std::vector<std::shared_ptr<api::IMessageEntity>> clamped;
    clamped.reserve(entities.size());
    for (auto& ent : entities) {
        if (!ent) continue;
        bool keep = true;
        bool handled = visit_entity_span(ent, [&](int32_t& offset, int32_t& length, const auto&) {
            if (offset < 0) {
                length += offset;
                offset = 0;
            }
            if (offset >= max_utf16_len || length <= 0) {
                keep = false;
                return;
            }
            if (offset + length > max_utf16_len) {
                length = max_utf16_len - offset;
            }
            if (length <= 0) {
                keep = false;
            }
        });
        if (!handled || keep) {
            clamped.push_back(std::move(ent));
        }
    }
    entities = std::move(clamped);
}

} // namespace detail

/// Parses Telegram-flavored HTML into plain UTF-8 text and clamped UTF-16 message entities.
inline ParsedText parse_html(std::string_view html) {
    ParsedText res;
    struct OpenTag {
        std::string name;
        int32_t utf16_offset = 0;
        std::string attr;
        bool collapsed = false;
    };
    std::vector<OpenTag> stack;
    int32_t cur_utf16 = 0;

    auto append_text = [&](std::string_view s) {
        if (s.empty()) return;
        res.text.append(s);
        cur_utf16 += utf16_length(s);
    };

    auto emit_entity = [&](const OpenTag& open, int32_t end_utf16) {
        const int32_t len = end_utf16 - open.utf16_offset;
        if (len <= 0) return;

        const std::string& name = open.name;
        if (name == "b" || name == "strong") {
            auto e = std::make_shared<api::messageEntityBold>();
            e->offset = open.utf16_offset;
            e->length = len;
            res.entities.push_back(std::move(e));
        } else if (name == "i" || name == "em") {
            auto e = std::make_shared<api::messageEntityItalic>();
            e->offset = open.utf16_offset;
            e->length = len;
            res.entities.push_back(std::move(e));
        } else if (name == "u" || name == "ins") {
            auto e = std::make_shared<api::messageEntityUnderline>();
            e->offset = open.utf16_offset;
            e->length = len;
            res.entities.push_back(std::move(e));
        } else if (name == "s" || name == "strike" || name == "del") {
            auto e = std::make_shared<api::messageEntityStrike>();
            e->offset = open.utf16_offset;
            e->length = len;
            res.entities.push_back(std::move(e));
        } else if (name == "code") {
            auto e = std::make_shared<api::messageEntityCode>();
            e->offset = open.utf16_offset;
            e->length = len;
            res.entities.push_back(std::move(e));
        } else if (name == "pre") {
            auto e = std::make_shared<api::messageEntityPre>();
            e->offset = open.utf16_offset;
            e->length = len;
            e->language = open.attr;
            res.entities.push_back(std::move(e));
        } else if (name == "blockquote") {
            auto e = std::make_shared<api::messageEntityBlockquote>();
            e->offset = open.utf16_offset;
            e->length = len;
            e->collapsed = open.collapsed;
            res.entities.push_back(std::move(e));
        } else if (name == "tg-spoiler" || (name == "span" && open.attr == "tg-spoiler")) {
            auto e = std::make_shared<api::messageEntitySpoiler>();
            e->offset = open.utf16_offset;
            e->length = len;
            res.entities.push_back(std::move(e));
        } else if (name == "a" && !open.attr.empty()) {
            auto e = std::make_shared<api::messageEntityTextUrl>();
            e->offset = open.utf16_offset;
            e->length = len;
            e->url = open.attr;
            res.entities.push_back(std::move(e));
        } else if (name == "tg-emoji" && !open.attr.empty()) {
            try {
                int64_t doc_id = std::stoll(open.attr);
                auto e = std::make_shared<api::messageEntityCustomEmoji>();
                e->offset = open.utf16_offset;
                e->length = len;
                e->document_id = doc_id;
                res.entities.push_back(std::move(e));
            } catch (...) {}
        }
    };

    auto extract_attr = [](std::string_view tag, std::string_view attr_name) -> std::string {
        auto is_ws = [](char ch) {
            return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
        };
        size_t pos = 0;
        while (pos < tag.size()) {
            size_t found = tag.find(attr_name, pos);
            if (found == std::string_view::npos) return "";

            // Require whitespace before the attribute name so substrings like "data-href" do not match "href".
            if (found == 0 || !is_ws(tag[found - 1])) {
                pos = found + 1;
                continue;
            }
            size_t cur = found + attr_name.size();
            while (cur < tag.size() && is_ws(tag[cur])) ++cur;
            if (cur >= tag.size() || tag[cur] != '=') {
                pos = found + 1;
                continue;
            }
            ++cur;
            while (cur < tag.size() && is_ws(tag[cur])) ++cur;
            if (cur >= tag.size()) return "";
            char quote = tag[cur];
            if (quote != '"' && quote != '\'') {
                pos = found + 1;
                continue;
            }
            ++cur;
            size_t end = tag.find(quote, cur);
            if (end == std::string_view::npos) return "";
            return decode_html_text(tag.substr(cur, end - cur));
        }
        return "";
    };

    size_t i = 0;
    const size_t n = html.size();
    while (i < n) {
        if (html[i] == '<') {
            size_t close = html.find('>', i + 1);
            if (close == std::string_view::npos) {
                append_text(html.substr(i, 1));
                i++;
                continue;
            }
            std::string_view raw_tag = html.substr(i + 1, close - i - 1);
            if (!raw_tag.empty() && raw_tag[0] == '/') {
                std::string_view name_sv = raw_tag.substr(1);
                while (!name_sv.empty() && name_sv.back() == ' ') name_sv.remove_suffix(1);
                std::string name(name_sv);
                for (int idx = static_cast<int>(stack.size()) - 1; idx >= 0; --idx) {
                    if (stack[idx].name == name) {
                        OpenTag open = std::move(stack[idx]);
                        stack.erase(stack.begin() + idx);
                        emit_entity(open, cur_utf16);
                        break;
                    }
                }
            } else {
                size_t sp = raw_tag.find_first_of(" \t\n/");
                std::string name(sp == std::string_view::npos ? raw_tag : raw_tag.substr(0, sp));
                if (name == "br") {
                    append_text("\n");
                    i = close + 1;
                    continue;
                }
                OpenTag ot;
                ot.name = name;
                ot.utf16_offset = cur_utf16;
                if (name == "a") {
                    ot.attr = extract_attr(raw_tag, "href");
                } else if (name == "tg-emoji") {
                    ot.attr = extract_attr(raw_tag, "emoji-id");
                } else if (name == "pre") {
                    ot.attr = extract_attr(raw_tag, "language");
                } else if (name == "span") {
                    ot.attr = extract_attr(raw_tag, "class");
                } else if (name == "blockquote") {
                    ot.collapsed = (raw_tag.find("expandable") != std::string_view::npos);
                }
                stack.push_back(std::move(ot));
            }
            i = close + 1;
        } else if (html[i] == '&') {
            size_t semi = html.find(';', i + 1);
            if (semi != std::string_view::npos && semi - i <= 12) {
                std::string dec = decode_html_entity(html.substr(i + 1, semi - i - 1));
                if (!dec.empty()) {
                    append_text(dec);
                } else {
                    append_text(html.substr(i, semi - i + 1));
                }
                i = semi + 1;
            } else {
                append_text("&");
                i++;
            }
        } else {
            size_t next = html.find_first_of("<&", i);
            if (next == std::string_view::npos) next = n;
            append_text(html.substr(i, next - i));
            i = next;
        }
    }

    // Auto-close any remaining open tags so truncated HTML never drops formatting.
    while (!stack.empty()) {
        emit_entity(stack.back(), cur_utf16);
        stack.pop_back();
    }

    // Telegram trims trailing whitespace before validating entity offsets; match that locally.
    while (!res.text.empty() && (res.text.back() == ' ' || res.text.back() == '\t' ||
                                 res.text.back() == '\r' || res.text.back() == '\n')) {
        res.text.pop_back();
    }
    detail::clamp_entities(res.entities, utf16_length(res.text));
    return res;
}

/// Splits a `ParsedText` into chunks of at most `max_utf16_chars` UTF-16 units, preserving entity slices.
inline std::vector<ParsedText> split_parsed_text(const ParsedText& parsed, int32_t max_utf16_chars = 4000) {
    std::vector<ParsedText> chunks;
    if (parsed.text.empty()) return chunks;
    if (max_utf16_chars < 8) max_utf16_chars = 8;

    const std::string& text = parsed.text;
    const size_t n = text.size();

    size_t byte_start = 0;
    int32_t utf16_start = 0;

    while (byte_start < n) {
        size_t i = byte_start;
        int32_t units = 0;
        size_t last_nl = std::string::npos;
        int32_t last_nl_units = 0;
        size_t last_sp = std::string::npos;
        int32_t last_sp_units = 0;

        while (i < n) {
            unsigned char c = static_cast<unsigned char>(text[i]);
            size_t cp_bytes = 1;
            uint32_t cp = c;
            if (c < 0x80) {
                cp_bytes = 1;
            } else if ((c >> 5) == 0x6 && i + 1 < n) {
                cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3F);
                cp_bytes = 2;
            } else if ((c >> 4) == 0xE && i + 2 < n) {
                cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 6) |
                     (static_cast<unsigned char>(text[i + 2]) & 0x3F);
                cp_bytes = 3;
            } else if ((c >> 3) == 0x1E && i + 3 < n) {
                cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 12) |
                     ((static_cast<unsigned char>(text[i + 2]) & 0x3F) << 6) |
                     (static_cast<unsigned char>(text[i + 3]) & 0x3F);
                cp_bytes = 4;
            }
            const int32_t cp_units = (cp >= 0x10000) ? 2 : 1;
            if (units + cp_units > max_utf16_chars) break;

            if (text[i] == '\n') {
                last_nl = i + 1;
                last_nl_units = units + cp_units;
            } else if (text[i] == ' ') {
                last_sp = i + 1;
                last_sp_units = units + cp_units;
            }
            i += cp_bytes;
            units += cp_units;
        }

        size_t byte_end = i;
        int32_t chunk_units = units;
        if (i < n) {
            if (last_nl != std::string::npos && last_nl_units >= max_utf16_chars / 3) {
                byte_end = last_nl;
                chunk_units = last_nl_units;
            } else if (last_sp != std::string::npos && last_sp_units >= max_utf16_chars / 2) {
                byte_end = last_sp;
                chunk_units = last_sp_units;
            }
        }
        if (byte_end <= byte_start) {
            byte_end = std::min(n, byte_start + 1);
            chunk_units = utf16_length(std::string_view(text).substr(byte_start, byte_end - byte_start));
        }

        const int32_t utf16_end = utf16_start + chunk_units;
        ParsedText chunk;
        chunk.text = text.substr(byte_start, byte_end - byte_start);
        for (const auto& ent : parsed.entities) {
            if (!ent) continue;
            detail::visit_entity_span(ent, [&](int32_t offset, int32_t length, const auto&) {
                const int32_t e_end = offset + length;
                const int32_t s = std::max(offset, utf16_start);
                const int32_t e = std::min(e_end, utf16_end);
                if (e > s) {
                    if (auto sliced = detail::clone_entity_with_span(ent, s - utf16_start, e - s)) {
                        chunk.entities.push_back(std::move(sliced));
                    }
                }
            });
        }
        while (!chunk.text.empty() && (chunk.text.back() == ' ' || chunk.text.back() == '\t' ||
                                       chunk.text.back() == '\r' || chunk.text.back() == '\n')) {
            chunk.text.pop_back();
        }
        if (!chunk.text.empty()) {
            detail::clamp_entities(chunk.entities, utf16_length(chunk.text));
            chunks.push_back(std::move(chunk));
        }

        byte_start = byte_end;
        utf16_start = utf16_end;
    }

    return chunks;
}

inline SentMessage extract_sent_message(const std::shared_ptr<api::IUpdates>& upd) {
    SentMessage info;
    if (!upd) return info;
    auto scan = [&](const std::vector<std::shared_ptr<api::IUpdate>>& updates) {
        for (const auto& u : updates) {
            if (auto mid = std::dynamic_pointer_cast<api::updateMessageID>(u)) {
                if (info.message_id == 0) info.message_id = mid->id;
            } else if (auto unm = std::dynamic_pointer_cast<api::updateNewMessage>(u)) {
                if (auto m = std::dynamic_pointer_cast<api::message>(unm->message)) {
                    info.message_id = m->id;
                    info.date = m->date;
                }
            } else if (auto ucm = std::dynamic_pointer_cast<api::updateNewChannelMessage>(u)) {
                if (auto m = std::dynamic_pointer_cast<api::message>(ucm->message)) {
                    info.message_id = m->id;
                    info.date = m->date;
                }
            } else if (auto uem = std::dynamic_pointer_cast<api::updateEditMessage>(u)) {
                if (auto m = std::dynamic_pointer_cast<api::message>(uem->message)) {
                    info.message_id = m->id;
                    info.date = m->date;
                }
            } else if (auto uecm = std::dynamic_pointer_cast<api::updateEditChannelMessage>(u)) {
                if (auto m = std::dynamic_pointer_cast<api::message>(uecm->message)) {
                    info.message_id = m->id;
                    info.date = m->date;
                }
            }
        }
    };
    if (auto u = std::dynamic_pointer_cast<api::updates>(upd)) {
        info.date = u->date;
        scan(u->updates);
    } else if (auto uc = std::dynamic_pointer_cast<api::updatesCombined>(upd)) {
        info.date = uc->date;
        scan(uc->updates);
    } else if (auto us = std::dynamic_pointer_cast<api::updateShort>(upd)) {
        info.date = us->date;
        scan({us->update});
    } else if (auto usm = std::dynamic_pointer_cast<api::updateShortSentMessage>(upd)) {
        info.message_id = usm->id;
        info.date = usm->date;
    }
    return info;
}

} // namespace auragram
