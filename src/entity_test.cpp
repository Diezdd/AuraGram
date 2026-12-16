#include "auragram/storage/entity_cache.hpp"
#include "auragram/client.hpp"
#include <iostream>
#include <cstdlib>
#ifndef AURAGRAM_CHECK
#define AURAGRAM_CHECK(expr) do { if (!(expr)) { std::cerr << "AURAGRAM_CHECK failed at " << __FILE__ << ":" << __LINE__ << ": " #expr "\n"; std::abort(); } } while(0)
#endif

#include <filesystem>

using namespace auragram::storage;

void test_in_memory_cache() {
    std::cout << "[Test] Running in-memory entity cache tests...\n";
    EntityCache cache(":memory:");

    AURAGRAM_CHECK(cache.count() == 0);
    AURAGRAM_CHECK(!cache.exists(12345));

    // 1. cache_user
    cache.cache_user(1001, 9876543210LL, "alice");
    AURAGRAM_CHECK(cache.count() == 1);
    AURAGRAM_CHECK(cache.exists(1001));

    auto hash = cache.get_access_hash(1001);
    AURAGRAM_CHECK(hash.has_value());
    AURAGRAM_CHECK(*hash == 9876543210LL);

    // 2. resolve_username with and without @, and case insensitive
    auto resolved_id = cache.resolve_username("alice");
    AURAGRAM_CHECK(resolved_id.has_value() && *resolved_id == 1001);

    resolved_id = cache.resolve_username("@alice");
    AURAGRAM_CHECK(resolved_id.has_value() && *resolved_id == 1001);

    resolved_id = cache.resolve_username("@ALICE");
    AURAGRAM_CHECK(resolved_id.has_value() && *resolved_id == 1001);

    resolved_id = cache.resolve_username("nonexistent");
    AURAGRAM_CHECK(!resolved_id.has_value());

    // 3. get_type
    auto type = cache.get_type(1001);
    AURAGRAM_CHECK(type.has_value() && *type == EntityType::USER);

    // 4. get_entity
    auto info = cache.get_entity(1001);
    AURAGRAM_CHECK(info.has_value());
    AURAGRAM_CHECK(info->peer_id == 1001);
    AURAGRAM_CHECK(info->access_hash == 9876543210LL);
    AURAGRAM_CHECK(info->username == "alice");
    AURAGRAM_CHECK(info->type == EntityType::USER);

    // 5. get_entity_by_username
    auto info_by_u = cache.get_entity_by_username("@Alice");
    AURAGRAM_CHECK(info_by_u.has_value());
    AURAGRAM_CHECK(info_by_u->peer_id == 1001);

    // 6. cache_chat
    cache.cache_chat(2001, 112233LL, "developers_chat");
    AURAGRAM_CHECK(cache.count() == 2);
    AURAGRAM_CHECK(cache.get_access_hash(2001) == 112233LL);
    AURAGRAM_CHECK(cache.resolve_username("developers_chat") == 2001);
    AURAGRAM_CHECK(cache.get_type(2001) == EntityType::CHAT);

    // 7. cache_channel
    cache.cache_channel(3001, 445566LL, "announcements");
    AURAGRAM_CHECK(cache.count() == 3);
    AURAGRAM_CHECK(cache.get_access_hash(3001) == 445566LL);
    AURAGRAM_CHECK(cache.resolve_username("@announcements") == 3001);
    AURAGRAM_CHECK(cache.get_type(3001) == EntityType::CHANNEL);

    // 8. Partial update: caching user again without username preserves existing username
    cache.cache_user(1001, 9876543210LL, "");
    auto alice_info = cache.get_entity(1001);
    AURAGRAM_CHECK(alice_info.has_value());
    AURAGRAM_CHECK(alice_info->username == "alice");

    // 9. Partial update: caching chat with access_hash 0 preserves existing access_hash
    cache.cache_chat(2001, 0, "developers_chat");
    AURAGRAM_CHECK(cache.get_access_hash(2001) == 112233LL);

    // 10. remove_entity
    AURAGRAM_CHECK(cache.remove_entity(1001));
    AURAGRAM_CHECK(!cache.exists(1001));
    AURAGRAM_CHECK(!cache.get_access_hash(1001).has_value());
    AURAGRAM_CHECK(!cache.resolve_username("alice").has_value());
    AURAGRAM_CHECK(cache.count() == 2);

    // 11. clear
    cache.clear();
    AURAGRAM_CHECK(cache.count() == 0);
    AURAGRAM_CHECK(!cache.exists(2001));
    AURAGRAM_CHECK(!cache.exists(3001));

    std::cout << "[Test] In-memory entity cache tests PASSED!\n";
}

void test_sqlite_session_integration() {
    std::cout << "[Test] Running SqliteSession integration tests...\n";
    const std::string test_db = "test_shared_session.sqlite";
    if (std::filesystem::exists(test_db)) {
        std::filesystem::remove(test_db);
    }

    {
        // Test sharing the same sqlite3 handle between SqliteSession and EntityCache
        auragram::SqliteSession session(test_db);
        session.save(4, std::vector<uint8_t>(256, 0x42), 12345678, 50);

        EntityCache cache(session.get_db());
        cache.cache_user(555, 777888999LL, "test_user");
        cache.cache_chat(666, 111222333LL, "test_group");

        AURAGRAM_CHECK(cache.get_access_hash(555) == 777888999LL);
        AURAGRAM_CHECK(cache.resolve_username("test_user") == 555);
    }

    {
        // Verify both tables persist in the file and can be loaded
        auragram::SqliteSession session(test_db);
        AURAGRAM_CHECK(session.load());
        AURAGRAM_CHECK(session.dc_id == 4);
        AURAGRAM_CHECK(session.server_salt == 12345678);
        AURAGRAM_CHECK(session.time_offset == 50);

        // Standalone EntityCache opening the same file directly
        EntityCache cache(test_db);
        AURAGRAM_CHECK(cache.get_access_hash(555) == 777888999LL);
        AURAGRAM_CHECK(cache.get_access_hash(666) == 111222333LL);
        AURAGRAM_CHECK(cache.resolve_username("@test_user") == 555);
        AURAGRAM_CHECK(cache.resolve_username("test_group") == 666);
    }

    // Clean up
    if (std::filesystem::exists(test_db)) {
        std::filesystem::remove(test_db);
    }

    std::cout << "[Test] SqliteSession integration tests PASSED!\n";
}

void test_client_send_reaction() {
    std::cout << "[Test] Running send_reaction and resolve_peer tests...\n";
    boost::asio::io_context io;
    auragram::TelegramClient client(io);

    auto& cache = client.entity_cache();
    cache.cache_user(1001, 9876543210LL, "alice");
    cache.cache_chat(2001, 0, "developers_chat");
    cache.cache_channel(3001, 445566LL, "announcements");

    // 1. Resolve user by username with and without @
    auto p1 = client.resolve_peer("alice");
    auto user1 = std::dynamic_pointer_cast<auragram::api::inputPeerUser>(p1);
    AURAGRAM_CHECK(user1 != nullptr);
    AURAGRAM_CHECK(user1->user_id == 1001);
    AURAGRAM_CHECK(user1->access_hash == 9876543210LL);

    auto p2 = client.resolve_peer("@alice");
    auto user2 = std::dynamic_pointer_cast<auragram::api::inputPeerUser>(p2);
    AURAGRAM_CHECK(user2 != nullptr);
    AURAGRAM_CHECK(user2->user_id == 1001);

    // 2. Resolve user by numeric string
    auto p3 = client.resolve_peer("1001");
    auto user3 = std::dynamic_pointer_cast<auragram::api::inputPeerUser>(p3);
    AURAGRAM_CHECK(user3 != nullptr);
    AURAGRAM_CHECK(user3->user_id == 1001);

    // 3. Resolve chat
    auto p4 = client.resolve_peer("developers_chat");
    auto chat1 = std::dynamic_pointer_cast<auragram::api::inputPeerChat>(p4);
    AURAGRAM_CHECK(chat1 != nullptr);
    AURAGRAM_CHECK(chat1->chat_id == 2001);

    // 4. Resolve channel
    auto p5 = client.resolve_peer("@announcements");
    auto chan1 = std::dynamic_pointer_cast<auragram::api::inputPeerChannel>(p5);
    AURAGRAM_CHECK(chan1 != nullptr);
    AURAGRAM_CHECK(chan1->channel_id == 3001);
    AURAGRAM_CHECK(chan1->access_hash == 445566LL);

    // 5. Resolve self
    auto p6 = client.resolve_peer("me");
    AURAGRAM_CHECK(std::dynamic_pointer_cast<auragram::api::inputPeerSelf>(p6) != nullptr);

    auto p7 = client.resolve_peer("self");
    AURAGRAM_CHECK(std::dynamic_pointer_cast<auragram::api::inputPeerSelf>(p7) != nullptr);

    // 6. Unknown peer throws
    bool threw = false;
    try {
        client.resolve_peer("unknown_entity_not_cached");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    AURAGRAM_CHECK(threw);

    // 7. Verify messages_sendReaction serialization with reactionEmoji
    auragram::api::messages_sendReaction req;
    req.flags = 1;
    req.big = false;
    req.add_to_recent = false;
    req.peer = user1;
    req.msg_id = 777;

    auto emoji = std::make_shared<auragram::api::reactionEmoji>();
    emoji->emoticon = "👍";
    req.reaction = std::vector<std::shared_ptr<auragram::api::IReaction>>{emoji};

    auragram::mtproto::BinaryWriter writer;
    req.serialize(writer);

    auto bytes = writer.release_buffer();
    auragram::mtproto::BinaryReader reader(bytes);

    uint32_t ctor_id = reader.read_int32();
    AURAGRAM_CHECK(ctor_id == auragram::api::messages_sendReaction::ID);
    uint32_t flags = reader.read_int32();
    AURAGRAM_CHECK(flags == 1);

    uint32_t peer_ctor = reader.read_int32();
    AURAGRAM_CHECK(peer_ctor == auragram::api::inputPeerUser::ID);
    int64_t uid = reader.read_int64();
    AURAGRAM_CHECK(uid == 1001);
    int64_t ahash = reader.read_int64();
    AURAGRAM_CHECK(ahash == 9876543210LL);

    int32_t mid = reader.read_int32();
    AURAGRAM_CHECK(mid == 777);

    uint32_t vec_magic = reader.read_int32();
    AURAGRAM_CHECK(vec_magic == 0x1cb5c415);
    int32_t vec_len = reader.read_int32();
    AURAGRAM_CHECK(vec_len == 1);

    uint32_t reaction_ctor = reader.read_int32();
    AURAGRAM_CHECK(reaction_ctor == auragram::api::reactionEmoji::ID);
    std::string emoji_str = reader.read_string();
    AURAGRAM_CHECK(emoji_str == "👍");

    std::cout << "[Test] send_reaction and resolve_peer tests PASSED!\n";
}

void test_join_leave_chat() {
    std::cout << "[Test] Running join_chat and leave_chat parsing/serialization tests...\n";

    // 1. Test parse_chat_link
    auto r1 = auragram::parse_chat_link("https://t.me/joinchat/AAAAAFM_...");
    AURAGRAM_CHECK(r1.type == auragram::ChatLinkType::InviteHash && r1.value == "AAAAAFM_...");

    auto r2 = auragram::parse_chat_link("http://t.me/joinchat/AAAAAFM_...");
    AURAGRAM_CHECK(r2.type == auragram::ChatLinkType::InviteHash && r2.value == "AAAAAFM_...");

    auto r3 = auragram::parse_chat_link("t.me/joinchat/AAAAAFM_...");
    AURAGRAM_CHECK(r3.type == auragram::ChatLinkType::InviteHash && r3.value == "AAAAAFM_...");

    auto r4 = auragram::parse_chat_link("https://t.me/+AAAAAFM_...");
    AURAGRAM_CHECK(r4.type == auragram::ChatLinkType::InviteHash && r4.value == "AAAAAFM_...");

    auto r5 = auragram::parse_chat_link("t.me/+AAAAAFM_...");
    AURAGRAM_CHECK(r5.type == auragram::ChatLinkType::InviteHash && r5.value == "AAAAAFM_...");

    auto r6 = auragram::parse_chat_link("+AAAAAFM_...");
    AURAGRAM_CHECK(r6.type == auragram::ChatLinkType::InviteHash && r6.value == "AAAAAFM_...");

    auto r7 = auragram::parse_chat_link("tg://join?invite=AAAAAFM_...");
    AURAGRAM_CHECK(r7.type == auragram::ChatLinkType::InviteHash && r7.value == "AAAAAFM_...");

    auto r8 = auragram::parse_chat_link("tg:join?invite=AAAAAFM_...");
    AURAGRAM_CHECK(r8.type == auragram::ChatLinkType::InviteHash && r8.value == "AAAAAFM_...");

    auto r9 = auragram::parse_chat_link("https://telegram.me/joinchat/AAAAAFM_...");
    AURAGRAM_CHECK(r9.type == auragram::ChatLinkType::InviteHash && r9.value == "AAAAAFM_...");

    auto r10 = auragram::parse_chat_link("https://t.me/my_channel");
    AURAGRAM_CHECK(r10.type == auragram::ChatLinkType::Username && r10.value == "my_channel");

    auto r11 = auragram::parse_chat_link("t.me/my_channel");
    AURAGRAM_CHECK(r11.type == auragram::ChatLinkType::Username && r11.value == "my_channel");

    auto r12 = auragram::parse_chat_link("@my_channel");
    AURAGRAM_CHECK(r12.type == auragram::ChatLinkType::Username && r12.value == "my_channel");

    auto r13 = auragram::parse_chat_link("my_channel");
    AURAGRAM_CHECK(r13.type == auragram::ChatLinkType::Username && r13.value == "my_channel");

    auto r14 = auragram::TelegramClient::parse_link("https://t.me/+invite_hash");
    AURAGRAM_CHECK(r14.type == auragram::ChatLinkType::InviteHash && r14.value == "invite_hash");

    auto r15 = auragram::TelegramClient::parse_link("-1001234567890");
    AURAGRAM_CHECK(r15.type == auragram::ChatLinkType::ChatId && r15.chat_id == -1001234567890LL);

    // 2. Test messages_importChatInvite serialization
    {
        auragram::api::messages_importChatInvite req;
        req.hash = "test_invite_hash";

        auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto buf = w.release_buffer();

        auragram::mtproto::BinaryReader r(buf);
        AURAGRAM_CHECK(r.read_uint32() == auragram::api::messages_importChatInvite::ID);
        AURAGRAM_CHECK(r.read_string() == "test_invite_hash");
    }

    // 3. Test channels_joinChannel serialization
    {
        auto chan = std::make_shared<auragram::api::inputChannel>();
        chan->channel_id = 987654321;
        chan->access_hash = 1234567890123LL;

        auragram::api::channels_joinChannel req;
        req.channel = chan;

        auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto buf = w.release_buffer();

        auragram::mtproto::BinaryReader r(buf);
        AURAGRAM_CHECK(r.read_uint32() == auragram::api::channels_joinChannel::ID);
        AURAGRAM_CHECK(r.read_uint32() == 0); // Layer 237 flags (for_news = false)
        AURAGRAM_CHECK(r.read_uint32() == auragram::api::inputChannel::ID);
        AURAGRAM_CHECK(r.read_int64() == 987654321);
        AURAGRAM_CHECK(r.read_int64() == 1234567890123LL);
    }

    // 4. Test channels_leaveChannel serialization
    {
        auto chan = std::make_shared<auragram::api::inputChannel>();
        chan->channel_id = 987654321;
        chan->access_hash = 1234567890123LL;

        auragram::api::channels_leaveChannel req;
        req.channel = chan;

        auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto buf = w.release_buffer();

        auragram::mtproto::BinaryReader r(buf);
        AURAGRAM_CHECK(r.read_uint32() == auragram::api::channels_leaveChannel::ID);
        AURAGRAM_CHECK(r.read_uint32() == auragram::api::inputChannel::ID);
        AURAGRAM_CHECK(r.read_int64() == 987654321);
        AURAGRAM_CHECK(r.read_int64() == 1234567890123LL);
    }

    std::cout << "[Test] join_chat and leave_chat tests PASSED!\n";
}

[[maybe_unused]] static boost::asio::awaitable<void> test_chat_coro(auragram::TelegramClient& client) {
    co_await client.join_chat("https://t.me/joinchat/AAAAAFM_...");
    co_await client.join_chat("t.me/+AAAAAFM_...");
    co_await client.join_chat("https://t.me/my_channel");
    co_await client.join_chat("@my_channel");
    co_await client.join_chat("my_channel");
    co_await client.join_chat(-1001234567890LL);
    co_await client.leave_chat("https://t.me/joinchat/AAAAAFM_...");
    co_await client.leave_chat("t.me/+AAAAAFM_...");
    co_await client.leave_chat("https://t.me/my_channel");
    co_await client.leave_chat("@my_channel");
    co_await client.leave_chat("my_channel");
    co_await client.leave_chat(-1001234567890LL);
}

[[maybe_unused]] static boost::asio::awaitable<void> test_send_reaction_coro(auragram::TelegramClient& client) {
    co_await client.send_reaction("alice", 123, "👍");
    co_await client.send_reaction("@alice", 123, "👍");
    co_await client.send_reaction("1001", 123, "👍");
    co_await client.send_reaction(1001, 123, "👍");
}

void test_send_file_and_download_media() {
    std::cout << "[Test] Running send_file and download_media tests...\n";

    boost::asio::io_context io;
    auragram::TelegramClient client(io);

    auto& cache = client.entity_cache();
    cache.cache_user(1001, 9876543210LL, "alice");

    // 1. Verify messages_sendMedia serialization with inputMediaUploadedDocument
    {
        auragram::api::messages_sendMedia req;
        req.flags = 0;
        req.silent = false;
        req.background = false;
        req.clear_draft = false;
        req.noforwards = false;
        req.update_stickersets_order = false;
        req.invert_media = false;
        req.allow_paid_floodskip = false;

        auto peer = client.resolve_peer("alice");
        req.peer = peer;

        auto input_file = std::make_shared<auragram::api::inputFile>();
        input_file->id = 1122334455LL;
        input_file->parts = 3;
        input_file->name = "document.pdf";
        input_file->md5_checksum = "0123456789abcdef0123456789abcdef";

        auto doc_media = std::make_shared<auragram::api::inputMediaUploadedDocument>();
        doc_media->flags = 0;
        doc_media->nosound_video = false;
        doc_media->force_file = false;
        doc_media->spoiler = false;
        doc_media->file = input_file;
        doc_media->mime_type = "application/pdf";

        auto fn_attr = std::make_shared<auragram::api::documentAttributeFilename>();
        fn_attr->file_name = "document.pdf";
        doc_media->attributes.push_back(fn_attr);

        req.media = doc_media;
        req.message = "Here is the document";
        req.random_id = 9988776655LL;

        auragram::mtproto::BinaryWriter writer;
        req.serialize(writer);

        auto bytes = writer.release_buffer();
        auragram::mtproto::BinaryReader reader(bytes);

        uint32_t ctor_id = reader.read_int32();
        AURAGRAM_CHECK(ctor_id == auragram::api::messages_sendMedia::ID);
        uint32_t flags = reader.read_int32();
        AURAGRAM_CHECK(flags == 0);

        uint32_t peer_ctor = reader.read_int32();
        AURAGRAM_CHECK(peer_ctor == auragram::api::inputPeerUser::ID);
        AURAGRAM_CHECK(reader.read_int64() == 1001);
        AURAGRAM_CHECK(reader.read_int64() == 9876543210LL);

        uint32_t media_ctor = reader.read_int32();
        AURAGRAM_CHECK(media_ctor == auragram::api::inputMediaUploadedDocument::ID);
        uint32_t media_flags = reader.read_int32();
        AURAGRAM_CHECK(media_flags == 0);

        uint32_t file_ctor = reader.read_int32();
        AURAGRAM_CHECK(file_ctor == auragram::api::inputFile::ID);
        AURAGRAM_CHECK(reader.read_int64() == 1122334455LL);
        AURAGRAM_CHECK(reader.read_int32() == 3);
        AURAGRAM_CHECK(reader.read_string() == "document.pdf");
        AURAGRAM_CHECK(reader.read_string() == "0123456789abcdef0123456789abcdef");

        AURAGRAM_CHECK(reader.read_string() == "application/pdf");
        AURAGRAM_CHECK(reader.read_uint32() == 0x1cb5c415U);
        AURAGRAM_CHECK(reader.read_int32() == 1);
        AURAGRAM_CHECK(reader.read_uint32() == auragram::api::documentAttributeFilename::ID);
        AURAGRAM_CHECK(reader.read_string() == "document.pdf");
        AURAGRAM_CHECK(reader.read_string() == "Here is the document");
        AURAGRAM_CHECK(reader.read_int64() == 9988776655LL);
    }

    // 2. Verify messages_sendMedia serialization with inputMediaUploadedPhoto
    {
        auragram::api::messages_sendMedia req;
        req.flags = 0;
        req.silent = false;
        req.background = false;
        req.clear_draft = false;
        req.noforwards = false;
        req.update_stickersets_order = false;
        req.invert_media = false;
        req.allow_paid_floodskip = false;
        req.peer = client.resolve_peer("1001");

        auto input_file = std::make_shared<auragram::api::inputFile>();
        input_file->id = 5544332211LL;
        input_file->parts = 1;
        input_file->name = "photo.jpg";
        input_file->md5_checksum = "abcdefabcdefabcdefabcdefabcdefab";

        auto photo_media = std::make_shared<auragram::api::inputMediaUploadedPhoto>();
        photo_media->flags = 0;
        photo_media->spoiler = false;
        photo_media->live_photo = false;
        photo_media->file = input_file;

        req.media = photo_media;
        req.message = "Photo caption";
        req.random_id = 112233LL;

        auragram::mtproto::BinaryWriter writer;
        req.serialize(writer);

        auto bytes = writer.release_buffer();
        auragram::mtproto::BinaryReader reader(bytes);

        AURAGRAM_CHECK(reader.read_uint32() == auragram::api::messages_sendMedia::ID);
        AURAGRAM_CHECK(reader.read_uint32() == 0); // flags

        AURAGRAM_CHECK(reader.read_uint32() == auragram::api::inputPeerUser::ID);
        AURAGRAM_CHECK(reader.read_int64() == 1001);
        AURAGRAM_CHECK(reader.read_int64() == 9876543210LL);

        AURAGRAM_CHECK(reader.read_uint32() == auragram::api::inputMediaUploadedPhoto::ID);
        AURAGRAM_CHECK(reader.read_uint32() == 0); // media flags
        AURAGRAM_CHECK(reader.read_uint32() == auragram::api::inputFile::ID);
        AURAGRAM_CHECK(reader.read_int64() == 5544332211LL);
        AURAGRAM_CHECK(reader.read_int32() == 1);
        AURAGRAM_CHECK(reader.read_string() == "photo.jpg");
        AURAGRAM_CHECK(reader.read_string() == "abcdefabcdefabcdefabcdefabcdefab");

        AURAGRAM_CHECK(reader.read_string() == "Photo caption");
        AURAGRAM_CHECK(reader.read_int64() == 112233LL);
    }

    // 3. Verify inputDocumentFileLocation and inputPhotoFileLocation serialization
    {
        auragram::api::inputDocumentFileLocation doc_loc;
        doc_loc.id = 12345678;
        doc_loc.access_hash = 87654321;
        doc_loc.file_reference = {0x01, 0x02, 0x03};
        doc_loc.thumb_size = "m";

        auragram::mtproto::BinaryWriter w;
        doc_loc.serialize(w);
        auto b = w.release_buffer();
        auragram::mtproto::BinaryReader r(b);

        AURAGRAM_CHECK(r.read_uint32() == auragram::api::inputDocumentFileLocation::ID);
        AURAGRAM_CHECK(r.read_int64() == 12345678);
        AURAGRAM_CHECK(r.read_int64() == 87654321);
        auto ref = r.read_bytes();
        AURAGRAM_CHECK(ref.size() == 3 && ref[0] == 0x01 && ref[2] == 0x03);
        AURAGRAM_CHECK(r.read_string() == "m");
    }

    std::cout << "[Test] send_file and download_media tests PASSED!\n";
}

[[maybe_unused]] static boost::asio::awaitable<void> test_send_file_coro(auragram::TelegramClient& client) {
    std::optional<std::vector<std::vector<auragram::InlineButton>>> kb;

    // String peer
    co_await client.send_file("alice", "test.txt");
    co_await client.send_file("@alice", "test.txt", "my caption");
    co_await client.send_file("1001", "test.jpg", true);
    co_await client.send_file("alice", "test.jpg", "caption", true);
    co_await client.send_file("alice", "test.txt", kb);

    // Int64 peer
    co_await client.send_file(1001, "test.txt");
    co_await client.send_file(1001, "test.txt", "my caption");
    co_await client.send_file(1001, "test.jpg", true);
    co_await client.send_file(1001, "test.jpg", "caption", true);
    co_await client.send_file(1001, "test.txt", kb);

    // InputPeer pointer
    auto peer = client.resolve_peer(1001);
    co_await client.send_file(peer, "test.txt", "caption");

    // upload_file
    co_await client.upload_file("test.txt");
}

[[maybe_unused]] static boost::asio::awaitable<void> test_download_media_coro(auragram::TelegramClient& client) {
    auto loc = std::make_shared<auragram::api::inputDocumentFileLocation>();
    co_await client.download_media(loc, "dest.bin");
    co_await client.download_file(loc, "dest.bin");

    std::shared_ptr<auragram::api::IMessageMedia> media;
    co_await client.download_media(media, "dest.bin");
    co_await client.download_media(media);

    std::shared_ptr<auragram::api::IDocument> doc;
    co_await client.download_media(doc, "dest.bin");
    co_await client.download_media(doc);

    std::shared_ptr<auragram::api::IPhoto> photo;
    co_await client.download_media(photo, "dest.bin");
    co_await client.download_media(photo);

    auragram::api::message msg;
    co_await client.download_media(msg, "dest.bin");
    co_await client.download_media(msg);

    std::shared_ptr<auragram::api::IMessage> msg_ptr;
    co_await client.download_media(msg_ptr, "dest.bin");
    co_await client.download_media(msg_ptr);
}

int main() {
    try {
        test_in_memory_cache();
        test_sqlite_session_integration();
        test_client_send_reaction();
        test_join_leave_chat();
        test_send_file_and_download_media();
        std::cout << "All EntityCache and Client tests passed successfully!\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "EntityCache test failed: " << e.what() << "\n";
        return 1;
    }
}

