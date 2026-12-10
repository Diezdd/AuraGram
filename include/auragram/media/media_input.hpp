#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace auragram {

enum class MediaType {
    Auto,
    Photo,
    Video,
    Document,
    Audio,
    Voice,
    VideoNote,
    Animation,
};

struct MediaItem {
    MediaType type = MediaType::Auto;
    std::string file_path;
    std::vector<uint8_t> bytes;
    std::string filename = "file.bin";
    std::string mime_type;
    std::string caption;
    double duration = 0.0;
    int32_t width = 0;
    int32_t height = 0;
    bool supports_streaming = true;
    std::string title;
    std::string performer;

    static MediaItem from_file(std::string path, MediaType t = MediaType::Auto) {
        MediaItem item;
        item.type = t;
        item.filename = std::filesystem::path(path).filename().string();
        item.file_path = std::move(path);
        return item;
    }

    static MediaItem from_bytes(std::vector<uint8_t> data, std::string name, MediaType t = MediaType::Auto) {
        MediaItem item;
        item.type = t;
        item.bytes = std::move(data);
        item.filename = std::move(name);
        return item;
    }

    static MediaItem photo(std::vector<uint8_t> data, std::string name = "photo.jpg") {
        return from_bytes(std::move(data), std::move(name), MediaType::Photo);
    }

    static MediaItem photo(std::string path) {
        return from_file(std::move(path), MediaType::Photo);
    }

    static MediaItem video(std::vector<uint8_t> data,
                           std::string name = "video.mp4",
                           double dur = 0.0,
                           int32_t w = 0,
                           int32_t h = 0) {
        auto item = from_bytes(std::move(data), std::move(name), MediaType::Video);
        item.duration = dur;
        item.width = w;
        item.height = h;
        return item;
    }

    static MediaItem video(std::string path, double dur = 0.0, int32_t w = 0, int32_t h = 0) {
        auto item = from_file(std::move(path), MediaType::Video);
        item.duration = dur;
        item.width = w;
        item.height = h;
        return item;
    }

    static MediaItem document(std::vector<uint8_t> data, std::string name) {
        return from_bytes(std::move(data), std::move(name), MediaType::Document);
    }

    static MediaItem document(std::string path) {
        return from_file(std::move(path), MediaType::Document);
    }

    static MediaItem audio(std::vector<uint8_t> data,
                           std::string name,
                           double dur = 0.0,
                           std::string audio_title = "",
                           std::string audio_performer = "") {
        auto item = from_bytes(std::move(data), std::move(name), MediaType::Audio);
        item.duration = dur;
        item.title = std::move(audio_title);
        item.performer = std::move(audio_performer);
        return item;
    }

    static MediaItem voice(std::vector<uint8_t> data, double dur = 0.0) {
        auto item = from_bytes(std::move(data), "voice.ogg", MediaType::Voice);
        item.duration = dur;
        item.mime_type = "audio/ogg";
        return item;
    }

    static MediaItem animation(std::vector<uint8_t> data, std::string name = "animation.mp4") {
        auto item = from_bytes(std::move(data), std::move(name), MediaType::Animation);
        item.mime_type = "video/mp4";
        return item;
    }

    MediaType resolved_type() const {
        if (type != MediaType::Auto) return type;
        std::string ext = std::filesystem::path(filename).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".jpg" || ext == ".jpeg" || ext == ".png" || ext == ".webp") return MediaType::Photo;
        if (ext == ".mp4" || ext == ".mov" || ext == ".mkv" || ext == ".webm") return MediaType::Video;
        if (ext == ".mp3" || ext == ".flac" || ext == ".wav" || ext == ".m4a") return MediaType::Audio;
        if (ext == ".ogg" || ext == ".oga") return MediaType::Voice;
        if (ext == ".gif") return MediaType::Animation;
        return MediaType::Document;
    }

    std::string resolved_mime() const {
        if (!mime_type.empty()) return mime_type;
        std::string ext = std::filesystem::path(filename).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
        if (ext == ".png") return "image/png";
        if (ext == ".webp") return "image/webp";
        if (ext == ".gif") return "image/gif";
        if (ext == ".mp4" || ext == ".mov") return "video/mp4";
        if (ext == ".mp3") return "audio/mpeg";
        if (ext == ".ogg" || ext == ".oga") return "audio/ogg";
        if (ext == ".csv") return "text/csv";
        if (ext == ".json") return "application/json";
        if (ext == ".pdf") return "application/pdf";
        if (ext == ".txt") return "text/plain";
        if (ext == ".zip") return "application/zip";
        return "application/octet-stream";
    }
};

} // namespace auragram
