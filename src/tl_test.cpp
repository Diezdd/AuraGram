#include <cstdlib>
#ifndef AURAGRAM_CHECK
#define AURAGRAM_CHECK(expr) do { if (!(expr)) { std::cerr << "AURAGRAM_CHECK failed at " << __FILE__ << ":" << __LINE__ << ": " #expr "\n"; std::abort(); } } while(0)
#endif

#include <iostream>
#include <memory>
#include <vector>

#include "auragram/api/types.hpp"
#include "auragram/tl_builders.hpp"
#include "auragram/crypto/crypto.hpp"
#include "auragram/mtproto/binary_reader.hpp"
#include "auragram/mtproto/binary_writer.hpp"
#include "auragram/mtproto/mtproto_types.hpp"

namespace api = auragram::api;
namespace mtl = auragram::mtproto::tl;
using auragram::mtproto::BinaryReader;
using auragram::mtproto::BinaryWriter;

static void test_aes_ige_and_hash_crypto() {
    auto key = auragram::crypto::random_bytes(32);
    auto iv = auragram::crypto::random_bytes(32);
    std::vector<uint8_t> plaintext(64);
    for (size_t i = 0; i < plaintext.size(); ++i) {
        plaintext[i] = static_cast<uint8_t>((i * 37 + 11) & 0xFF);
    }

    auto cipher = auragram::crypto::aes_ige_encrypt(plaintext, key, iv);
    AURAGRAM_CHECK(cipher != plaintext);
    auto decrypted = auragram::crypto::aes_ige_decrypt(cipher, key, iv);
    AURAGRAM_CHECK(decrypted == plaintext);

    // Known MD5 vector: "abc" -> 900150983cd24fb0d6963f7d28e17f72
    auragram::crypto::Md5Digest md5;
    const std::string abc = "abc";
    md5.update(reinterpret_cast<const uint8_t*>(abc.data()), abc.size());
    AURAGRAM_CHECK(md5.final_hex() == "900150983cd24fb0d6963f7d28e17f72");

    // Known SHA-256 non-empty length check
    auto s256 = auragram::crypto::sha256({1, 2, 3});
    AURAGRAM_CHECK(s256.size() == 32);
    auto s1 = auragram::crypto::sha1({1, 2, 3});
    AURAGRAM_CHECK(s1.size() == 20);

    // Pollard's rho factorization check: 1000000007 * 1000000009 fits in 64 bits?
    // Actually 1000000007 * 1000000009 = 1.000000016e18 < 2^64 (1.844e19)
    uint64_t p = 0, q = 0;
    auragram::crypto::factorize(1000000007ULL * 1000000009ULL, p, q);
    AURAGRAM_CHECK(p == 1000000007ULL && q == 1000000009ULL);
}

static void test_flags_and_flags2_user_roundtrip() {
    api::user u;
    u.self = true;
    u.bot = true;
    u.premium = true;
    u.bot_business = true;       // flags2.11
    u.bot_forum_view = true;     // flags2.16
    u.id = 777123456LL;
    u.access_hash = 999888777666LL;
    u.first_name = "Diez";
    u.username = "diez_dev";
    u.bot_info_version = 42;
    u.bot_active_users = 1337;   // flags2.12
    u.linked_community_id = 555000111LL; // flags2.21

    auto extra_un = std::make_shared<api::username>();
    extra_un->active = true;
    extra_un->username = "diez_alt";
    u.usernames = std::vector<std::shared_ptr<api::IUsername>>{extra_un};

    BinaryWriter w;
    u.serialize(w);
    BinaryReader r(w.release_buffer());
    auto du = api::deserialize_as<api::user>(r);
    AURAGRAM_CHECK(r.eof());
    AURAGRAM_CHECK(du->self && du->bot && du->premium);
    AURAGRAM_CHECK(du->bot_business && du->bot_forum_view);
    AURAGRAM_CHECK(du->id == 777123456LL);
    AURAGRAM_CHECK(du->access_hash.has_value() && *du->access_hash == 999888777666LL);
    AURAGRAM_CHECK(du->first_name.has_value() && *du->first_name == "Diez");
    AURAGRAM_CHECK(du->username.has_value() && *du->username == "diez_dev");
    AURAGRAM_CHECK(du->bot_info_version.has_value() && *du->bot_info_version == 42);
    AURAGRAM_CHECK(du->bot_active_users.has_value() && *du->bot_active_users == 1337);
    AURAGRAM_CHECK(du->linked_community_id.has_value() && *du->linked_community_id == 555000111LL);
    AURAGRAM_CHECK(du->usernames.has_value() && du->usernames->size() == 1);
    auto dun = std::dynamic_pointer_cast<api::username>((*du->usernames)[0]);
    AURAGRAM_CHECK(dun && dun->active && dun->username == "diez_alt");
}

static void test_channel_and_message_shared_flags_roundtrip() {
    api::message msg;
    msg.out = true;
    msg.post = true;
    msg.id = 100500;
    auto peer = std::make_shared<api::peerChannel>();
    peer->channel_id = 200300400LL;
    msg.peer_id = peer;
    msg.date = 1795937200;
    msg.message = "Hello Layer 237!";
    // views and forwards share flags.10! Setting only views should write forwards=0 cleanly.
    msg.views = 42;
    msg.paid_message_stars = 100LL; // flags2.6

    auto bold = std::make_shared<api::messageEntityBold>();
    bold->offset = 0;
    bold->length = 5;
    msg.entities = std::vector<std::shared_ptr<api::IMessageEntity>>{bold};

    auto btn = std::make_shared<api::keyboardInlineButton>();
    btn->text = "Click";
    auto cb = std::make_shared<api::inlineButtonTypeCallback>();
    cb->data = {'o', 'k'};
    btn->type = cb;
    auto row = std::make_shared<api::keyboardInlineButtonRow>();
    row->buttons.push_back(btn);
    auto markup = std::make_shared<api::replyInlineMarkup>();
    markup->rows.push_back(row);
    msg.reply_markup = markup;

    BinaryWriter w;
    msg.serialize(w);
    auto bytes = w.release_buffer();

    BinaryReader r(bytes);
    auto decoded = api::deserialize_as<api::message>(r);
    AURAGRAM_CHECK(r.eof());
    AURAGRAM_CHECK(decoded->out == true);
    AURAGRAM_CHECK(decoded->post == true);
    AURAGRAM_CHECK(decoded->id == 100500);
    auto dpeer = std::dynamic_pointer_cast<api::peerChannel>(decoded->peer_id);
    AURAGRAM_CHECK(dpeer && dpeer->channel_id == 200300400LL);
    AURAGRAM_CHECK(decoded->message == "Hello Layer 237!");
    AURAGRAM_CHECK(decoded->views.has_value() && *decoded->views == 42);
    AURAGRAM_CHECK(decoded->forwards.has_value() && *decoded->forwards == 0);
    AURAGRAM_CHECK(decoded->paid_message_stars.has_value() && *decoded->paid_message_stars == 100LL);
    AURAGRAM_CHECK(decoded->entities.has_value() && decoded->entities->size() == 1);
    auto dmarkup = std::dynamic_pointer_cast<api::replyInlineMarkup>((*decoded->reply_markup));
    AURAGRAM_CHECK(dmarkup && dmarkup->rows.size() == 1);
}

static void test_mtproto_bare_vector_and_int128_roundtrip() {
    mtl::future_salts salts;
    salts.req_msg_id = 1234567890123456LL;
    salts.now = 1795900000;
    for (int i = 0; i < 3; ++i) {
        mtl::future_salt fs;
        fs.valid_since = 1795900000 + i * 100;
        fs.valid_until = 1795903600 + i * 100;
        fs.salt = 0x1122334455667788LL + i;
        salts.salts.push_back(fs);
    }

    BinaryWriter w;
    salts.serialize(w);
    auto buf = w.release_buffer();

    BinaryReader r(buf);
    auto decoded = mtl::deserialize_as<mtl::future_salts>(r);
    AURAGRAM_CHECK(r.eof());
    AURAGRAM_CHECK(decoded->req_msg_id == 1234567890123456LL);
    AURAGRAM_CHECK(decoded->now == 1795900000);
    AURAGRAM_CHECK(decoded->salts.size() == 3);
    AURAGRAM_CHECK(decoded->salts[2].salt == 0x112233445566778ALL);

    mtl::resPQ pq;
    pq.nonce.fill(0xAA);
    pq.server_nonce.fill(0x55);
    pq.pq = "testpq";
    pq.server_public_key_fingerprints = {111LL, 222LL};
    BinaryWriter w2;
    pq.serialize(w2);
    BinaryReader r2(w2.release_buffer());
    auto dpq = mtl::deserialize_as<mtl::resPQ>(r2);
    AURAGRAM_CHECK(r2.eof());
    AURAGRAM_CHECK(dpq->nonce[0] == 0xAA && dpq->server_nonce[15] == 0x55);
    AURAGRAM_CHECK(dpq->pq == "testpq");
    AURAGRAM_CHECK(dpq->server_public_key_fingerprints.size() == 2);
}

static void test_int256_and_invoke_layer_roundtrip() {
    api::phone_joinGroupCall req;
    req.muted = true;
    req.call = std::make_shared<api::inputGroupCall>();
    req.join_as = std::make_shared<api::inputPeerSelf>();
    std::array<uint8_t, 32> pk{};
    pk.fill(0x42);
    req.public_key = pk;
    req.block = std::vector<uint8_t>{1, 2, 3, 4};
    auto djson = std::make_shared<api::dataJSON>();
    djson->data = "{}";
    req.params = djson;

    api::invokeWithLayer wrap;
    wrap.layer = 237;
    wrap.query = std::make_shared<api::phone_joinGroupCall>(req);

    BinaryWriter w;
    wrap.serialize(w);
    BinaryReader r(w.release_buffer());
    auto dw = api::deserialize_as<api::invokeWithLayer>(r);
    AURAGRAM_CHECK(r.eof());
    AURAGRAM_CHECK(dw->layer == 237);
    auto dcall = std::dynamic_pointer_cast<api::phone_joinGroupCall>(dw->query);
    AURAGRAM_CHECK(dcall && dcall->muted && dcall->public_key.has_value() && (*dcall->public_key)[31] == 0x42);
    AURAGRAM_CHECK(dcall->block.has_value() && dcall->block->size() == 4);
}

static void test_layer_237_types_roundtrip() {
    // 1. messageEntityTonAddress & null constructor
    api::messageEntityTonAddress ton_ent;
    ton_ent.offset = 3;
    ton_ent.length = 48;
    BinaryWriter w1;
    ton_ent.serialize(w1);
    BinaryReader r1(w1.release_buffer());
    auto d_ton = api::deserialize_as<api::messageEntityTonAddress>(r1);
    AURAGRAM_CHECK(r1.eof() && d_ton->offset == 3 && d_ton->length == 48);

    // 2. botVerification updated with TextWithEntities description
    api::botVerification bv;
    bv.bot_id = 777001LL;
    bv.icon = 999888LL;
    auto desc = std::make_shared<api::textWithEntities>();
    desc->text = "Verified by AuraGram";
    auto bold = std::make_shared<api::messageEntityBold>();
    bold->offset = 12;
    bold->length = 8;
    desc->entities.push_back(bold);
    bv.description = desc;
    BinaryWriter w2;
    bv.serialize(w2);
    BinaryReader r2(w2.release_buffer());
    auto d_bv = api::deserialize_as<api::botVerification>(r2);
    AURAGRAM_CHECK(r2.eof() && d_bv->bot_id == 777001LL && d_bv->icon == 999888LL);
    auto d_desc = std::dynamic_pointer_cast<api::textWithEntities>(d_bv->description);
    AURAGRAM_CHECK(d_desc && d_desc->text == "Verified by AuraGram" && d_desc->entities.size() == 1);

    // 3. inputMediaWidget & messageMediaWidget
    api::inputMediaWidget wgt;
    wgt.allow_queries = true;
    wgt.shared_widget = true;
    wgt.width = 320;
    wgt.height = 180;
    wgt.html = "<div>ok</div>";
    wgt.public_data = "{\"k\":1}";
    BinaryWriter w3;
    wgt.serialize(w3);
    BinaryReader r3(w3.release_buffer());
    auto d_wgt = api::deserialize_as<api::inputMediaWidget>(r3);
    AURAGRAM_CHECK(r3.eof() && d_wgt->allow_queries && d_wgt->shared_widget && d_wgt->width == 320);
    AURAGRAM_CHECK(d_wgt->public_data.has_value() && *d_wgt->public_data == "{\"k\":1}");
}

static void test_tl_builders_helpers() {
    auto doc = std::make_shared<api::document>();
    doc->id = 424242LL;
    doc->access_hash = 987654LL;
    doc->file_reference = {1, 2, 3};

    auto sg = std::dynamic_pointer_cast<api::inputSavedStarGiftSlug>(
        auragram::tl::saved_gift_slug("Rare-1"));
    AURAGRAM_CHECK(sg && sg->slug == "Rare-1");

    auto sa = std::dynamic_pointer_cast<api::starsAmount>(auragram::tl::stars_amount(500, 25));
    AURAGRAM_CHECK(sa && sa->amount == 500 && sa->nanos == 25);

    auto ta = std::dynamic_pointer_cast<api::starsTonAmount>(auragram::tl::ton_amount(1000000000LL));
    AURAGRAM_CHECK(ta && ta->amount == 1000000000LL);

    auto es = std::dynamic_pointer_cast<api::emojiStatus>(auragram::tl::emoji_status(777LL, 1800000000));
    AURAGRAM_CHECK(es && es->document_id == 777LL && es->until && *es->until == 1800000000);

    auto rx = std::dynamic_pointer_cast<api::reactionEmoji>(auragram::tl::reaction("🔥"));
    AURAGRAM_CHECK(rx && rx->emoticon == "🔥");

    auto tab = std::dynamic_pointer_cast<api::profileTabGifts>(auragram::tl::tab_gifts());
    AURAGRAM_CHECK(tab != nullptr);

    auto flt = std::dynamic_pointer_cast<api::inputMessagesFilterPhoneCalls>(
        auragram::tl::filter_phone_calls(true));
    AURAGRAM_CHECK(flt && flt->missed);

    auto tone = std::dynamic_pointer_cast<api::inputAiComposeToneSlug>(
        auragram::tl::ai_tone_slug("concise"));
    AURAGRAM_CHECK(tone && tone->slug == "concise");

    auto si = std::dynamic_pointer_cast<api::inputStickerSetItem>(
        auragram::tl::sticker_item(doc, "😎", "cool"));
    AURAGRAM_CHECK(si && si->emoji == "😎" && si->keywords && *si->keywords == "cool");
    auto sid = std::dynamic_pointer_cast<api::inputDocument>(si->document);
    AURAGRAM_CHECK(sid && sid->id == 424242LL && sid->file_reference == std::vector<uint8_t>({1, 2, 3}));

    auto proto = std::dynamic_pointer_cast<api::phoneCallProtocol>(
        auragram::tl::call_protocol(65, 92, true, true, {"4.0.0"}));
    AURAGRAM_CHECK(proto && proto->min_layer == 65 && proto->max_layer == 92 && proto->udp_p2p);

    // Roundtrip a request built solely with auragram::tl helpers
    api::payments_updateStarGiftPrice req;
    req.stargift = auragram::tl::saved_gift(123);
    req.resell_amount = auragram::tl::stars_amount(999);
    BinaryWriter w;
    req.serialize(w);
    BinaryReader r(w.release_buffer());
    const uint32_t cid = r.read_uint32();
    AURAGRAM_CHECK(cid == api::payments_updateStarGiftPrice::ID);
    api::payments_updateStarGiftPrice dec;
    dec.deserialize_body(r);
    AURAGRAM_CHECK(r.eof());
    auto dec_g = std::dynamic_pointer_cast<api::inputSavedStarGiftUser>(dec.stargift);
    auto dec_a = std::dynamic_pointer_cast<api::starsAmount>(dec.resell_amount);
    AURAGRAM_CHECK(dec_g && dec_g->msg_id == 123 && dec_a && dec_a->amount == 999);
}

int main() {
    test_aes_ige_and_hash_crypto();
    test_flags_and_flags2_user_roundtrip();
    test_channel_and_message_shared_flags_roundtrip();
    test_mtproto_bare_vector_and_int128_roundtrip();
    test_int256_and_invoke_layer_roundtrip();
    test_layer_237_types_roundtrip();
    test_tl_builders_helpers();
    std::cout << "All TL & Crypto tests passed successfully!\n";
    return 0;
}
