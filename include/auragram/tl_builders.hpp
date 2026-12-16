#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "auragram/api/types.hpp"

namespace auragram::tl {

// ============================================================================
// Text, JSON & Basic Input References
// ============================================================================

inline std::shared_ptr<api::IDataJSON> data_json(std::string json) {
    auto d = std::make_shared<api::dataJSON>();
    d->data = std::move(json);
    return d;
}

inline std::shared_ptr<api::ITextWithEntities> text(
    std::string plain_text,
    std::vector<std::shared_ptr<api::IMessageEntity>> entities = {}) {
    auto t = std::make_shared<api::textWithEntities>();
    t->text = std::move(plain_text);
    t->entities = std::move(entities);
    return t;
}

inline std::shared_ptr<api::IInputDocument> input_document(
    int64_t id, int64_t access_hash, std::vector<uint8_t> file_reference = {}) {
    auto d = std::make_shared<api::inputDocument>();
    d->id = id;
    d->access_hash = access_hash;
    d->file_reference = std::move(file_reference);
    return d;
}

inline std::shared_ptr<api::IInputDocument> input_document(const std::shared_ptr<api::IDocument>& doc) {
    auto d = std::dynamic_pointer_cast<api::document>(doc);
    if (!d) {
        throw std::invalid_argument("tl::input_document: expected non-empty document");
    }
    return input_document(d->id, d->access_hash, d->file_reference);
}

inline std::shared_ptr<api::IInputPhoto> input_photo(
    int64_t id, int64_t access_hash, std::vector<uint8_t> file_reference = {}) {
    auto p = std::make_shared<api::inputPhoto>();
    p->id = id;
    p->access_hash = access_hash;
    p->file_reference = std::move(file_reference);
    return p;
}

inline std::shared_ptr<api::IInputPhoto> input_photo(const std::shared_ptr<api::IPhoto>& photo) {
    auto p = std::dynamic_pointer_cast<api::photo>(photo);
    if (!p) {
        throw std::invalid_argument("tl::input_photo: expected non-empty photo");
    }
    return input_photo(p->id, p->access_hash, p->file_reference);
}

inline std::shared_ptr<api::IInputReplyTo> reply_to_message(
    int32_t msg_id,
    std::optional<int32_t> top_msg_id = std::nullopt,
    const std::optional<std::string>& quote_text = std::nullopt) {
    auto r = std::make_shared<api::inputReplyToMessage>();
    r->reply_to_msg_id = msg_id;
    r->top_msg_id = top_msg_id;
    r->quote_text = quote_text;
    return r;
}

// ============================================================================
// Stars, StarGifts, Auctions & Invoices
// ============================================================================

inline std::shared_ptr<api::IStarsAmount> stars_amount(int64_t amount, int32_t nanos = 0) {
    auto s = std::make_shared<api::starsAmount>();
    s->amount = amount;
    s->nanos = nanos;
    return s;
}

inline std::shared_ptr<api::IStarsAmount> ton_amount(int64_t nanoton) {
    auto s = std::make_shared<api::starsTonAmount>();
    s->amount = nanoton;
    return s;
}

inline std::shared_ptr<api::IInputSavedStarGift> saved_gift(int32_t msg_id) {
    auto g = std::make_shared<api::inputSavedStarGiftUser>();
    g->msg_id = msg_id;
    return g;
}

inline std::shared_ptr<api::IInputSavedStarGift> saved_gift_slug(std::string slug) {
    auto g = std::make_shared<api::inputSavedStarGiftSlug>();
    g->slug = std::move(slug);
    return g;
}

inline std::shared_ptr<api::IInputSavedStarGift> saved_gift_chat(
    std::shared_ptr<api::IInputPeer> peer, int64_t saved_id) {
    auto g = std::make_shared<api::inputSavedStarGiftChat>();
    g->peer = std::move(peer);
    g->saved_id = saved_id;
    return g;
}

inline std::shared_ptr<api::IInputStarGiftAuction> auction_gift(int64_t gift_id) {
    auto a = std::make_shared<api::inputStarGiftAuction>();
    a->gift_id = gift_id;
    return a;
}

inline std::shared_ptr<api::IInputStarGiftAuction> auction_slug(std::string slug) {
    auto a = std::make_shared<api::inputStarGiftAuctionSlug>();
    a->slug = std::move(slug);
    return a;
}

inline std::shared_ptr<api::IInputInvoice> invoice_slug(std::string slug) {
    auto inv = std::make_shared<api::inputInvoiceSlug>();
    inv->slug = std::move(slug);
    return inv;
}

inline std::shared_ptr<api::IInputInvoice> invoice_message(
    std::shared_ptr<api::IInputPeer> peer, int32_t msg_id) {
    auto inv = std::make_shared<api::inputInvoiceMessage>();
    inv->peer = std::move(peer);
    inv->msg_id = msg_id;
    return inv;
}

inline std::shared_ptr<api::IInputInvoice> invoice_stars(
    std::shared_ptr<api::IInputStorePaymentPurpose> purpose) {
    auto inv = std::make_shared<api::inputInvoiceStars>();
    inv->purpose = std::move(purpose);
    return inv;
}

inline std::shared_ptr<api::IInputInvoice> invoice_star_gift(
    std::shared_ptr<api::IInputPeer> peer,
    int64_t gift_id,
    bool hide_name = false,
    bool include_upgrade = false,
    std::shared_ptr<api::ITextWithEntities> message = nullptr) {
    auto inv = std::make_shared<api::inputInvoiceStarGift>();
    inv->hide_name = hide_name;
    inv->include_upgrade = include_upgrade;
    inv->peer = std::move(peer);
    inv->gift_id = gift_id;
    if (message) inv->message = std::move(message);
    return inv;
}

inline std::shared_ptr<api::IInputInvoice> invoice_star_gift_resale(
    std::string slug,
    std::shared_ptr<api::IInputPeer> to_id,
    bool ton = false,
    bool show_name = false,
    std::shared_ptr<api::ITextWithEntities> message = nullptr) {
    auto inv = std::make_shared<api::inputInvoiceStarGiftResale>();
    inv->ton = ton;
    inv->show_name = show_name;
    inv->slug = std::move(slug);
    inv->to_id = std::move(to_id);
    if (message) inv->message = std::move(message);
    return inv;
}

// ============================================================================
// Emoji Statuses, Reactions, Paid Privacy & Profile Tabs
// ============================================================================

inline std::shared_ptr<api::IEmojiStatus> emoji_status_empty() {
    return std::make_shared<api::emojiStatusEmpty>();
}

inline std::shared_ptr<api::IEmojiStatus> emoji_status(
    int64_t document_id, std::optional<int32_t> until = std::nullopt) {
    auto es = std::make_shared<api::emojiStatus>();
    es->document_id = document_id;
    es->until = until;
    return es;
}

inline std::shared_ptr<api::IEmojiStatus> emoji_status_collectible(
    int64_t collectible_id, std::optional<int32_t> until = std::nullopt) {
    auto es = std::make_shared<api::inputEmojiStatusCollectible>();
    es->collectible_id = collectible_id;
    es->until = until;
    return es;
}

inline std::shared_ptr<api::IReaction> reaction_empty() {
    return std::make_shared<api::reactionEmpty>();
}

inline std::shared_ptr<api::IReaction> reaction(std::string emoticon) {
    auto r = std::make_shared<api::reactionEmoji>();
    r->emoticon = std::move(emoticon);
    return r;
}

inline std::shared_ptr<api::IReaction> reaction_custom(int64_t document_id) {
    auto r = std::make_shared<api::reactionCustomEmoji>();
    r->document_id = document_id;
    return r;
}

inline std::shared_ptr<api::IReaction> reaction_paid() {
    return std::make_shared<api::reactionPaid>();
}

inline std::shared_ptr<api::IPaidReactionPrivacy> paid_reaction_default() {
    return std::make_shared<api::paidReactionPrivacyDefault>();
}

inline std::shared_ptr<api::IPaidReactionPrivacy> paid_reaction_anonymous() {
    return std::make_shared<api::paidReactionPrivacyAnonymous>();
}

inline std::shared_ptr<api::IProfileTab> tab_posts() {
    return std::make_shared<api::profileTabPosts>();
}
inline std::shared_ptr<api::IProfileTab> tab_gifts() {
    return std::make_shared<api::profileTabGifts>();
}
inline std::shared_ptr<api::IProfileTab> tab_media() {
    return std::make_shared<api::profileTabMedia>();
}
inline std::shared_ptr<api::IProfileTab> tab_files() {
    return std::make_shared<api::profileTabFiles>();
}
inline std::shared_ptr<api::IProfileTab> tab_music() {
    return std::make_shared<api::profileTabMusic>();
}
inline std::shared_ptr<api::IProfileTab> tab_voice() {
    return std::make_shared<api::profileTabVoice>();
}
inline std::shared_ptr<api::IProfileTab> tab_links() {
    return std::make_shared<api::profileTabLinks>();
}
inline std::shared_ptr<api::IProfileTab> tab_gifs() {
    return std::make_shared<api::profileTabGifs>();
}

// ============================================================================
// Message Search Filters
// ============================================================================

inline std::shared_ptr<api::IMessagesFilter> filter_empty() {
    return std::make_shared<api::inputMessagesFilterEmpty>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_photos() {
    return std::make_shared<api::inputMessagesFilterPhotos>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_video() {
    return std::make_shared<api::inputMessagesFilterVideo>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_photo_video() {
    return std::make_shared<api::inputMessagesFilterPhotoVideo>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_document() {
    return std::make_shared<api::inputMessagesFilterDocument>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_url() {
    return std::make_shared<api::inputMessagesFilterUrl>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_gif() {
    return std::make_shared<api::inputMessagesFilterGif>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_voice() {
    return std::make_shared<api::inputMessagesFilterVoice>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_music() {
    return std::make_shared<api::inputMessagesFilterMusic>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_chat_photos() {
    return std::make_shared<api::inputMessagesFilterChatPhotos>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_phone_calls(bool missed = false) {
    auto f = std::make_shared<api::inputMessagesFilterPhoneCalls>();
    f->missed = missed;
    return f;
}
inline std::shared_ptr<api::IMessagesFilter> filter_round_voice() {
    return std::make_shared<api::inputMessagesFilterRoundVoice>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_round_video() {
    return std::make_shared<api::inputMessagesFilterRoundVideo>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_my_mentions() {
    return std::make_shared<api::inputMessagesFilterMyMentions>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_geo() {
    return std::make_shared<api::inputMessagesFilterGeo>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_contacts() {
    return std::make_shared<api::inputMessagesFilterContacts>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_pinned() {
    return std::make_shared<api::inputMessagesFilterPinned>();
}
inline std::shared_ptr<api::IMessagesFilter> filter_poll() {
    return std::make_shared<api::inputMessagesFilterPoll>();
}

// ============================================================================
// AI Compose Tones, Wallpapers, Themes, Stickers, Reports, Calls & Business
// ============================================================================

inline std::shared_ptr<api::IInputAiComposeTone> ai_tone_default(std::string tone) {
    auto t = std::make_shared<api::inputAiComposeToneDefault>();
    t->tone = std::move(tone);
    return t;
}

inline std::shared_ptr<api::IInputAiComposeTone> ai_tone_id(int64_t id, int64_t access_hash) {
    auto t = std::make_shared<api::inputAiComposeToneID>();
    t->id = id;
    t->access_hash = access_hash;
    return t;
}

inline std::shared_ptr<api::IInputAiComposeTone> ai_tone_slug(std::string slug) {
    auto t = std::make_shared<api::inputAiComposeToneSlug>();
    t->slug = std::move(slug);
    return t;
}

inline std::shared_ptr<api::IInputAiComposeTone> ai_tone_custom(std::string custom_prompt) {
    auto t = std::make_shared<api::inputAiComposeToneSingleUse>();
    t->custom_prompt = std::move(custom_prompt);
    return t;
}

inline std::shared_ptr<api::IInputWallPaper> wallpaper(int64_t id, int64_t access_hash) {
    auto w = std::make_shared<api::inputWallPaper>();
    w->id = id;
    w->access_hash = access_hash;
    return w;
}

inline std::shared_ptr<api::IInputWallPaper> wallpaper_slug(std::string slug) {
    auto w = std::make_shared<api::inputWallPaperSlug>();
    w->slug = std::move(slug);
    return w;
}

inline std::shared_ptr<api::IInputWallPaper> wallpaper_no_file(int64_t id) {
    auto w = std::make_shared<api::inputWallPaperNoFile>();
    w->id = id;
    return w;
}

inline std::shared_ptr<api::IInputTheme> theme(int64_t id, int64_t access_hash) {
    auto t = std::make_shared<api::inputTheme>();
    t->id = id;
    t->access_hash = access_hash;
    return t;
}

inline std::shared_ptr<api::IInputTheme> theme_slug(std::string slug) {
    auto t = std::make_shared<api::inputThemeSlug>();
    t->slug = std::move(slug);
    return t;
}

inline std::shared_ptr<api::IInputStickerSet> sticker_set_id(int64_t id, int64_t access_hash) {
    auto s = std::make_shared<api::inputStickerSetID>();
    s->id = id;
    s->access_hash = access_hash;
    return s;
}

inline std::shared_ptr<api::IInputStickerSet> sticker_set_short(std::string short_name) {
    auto s = std::make_shared<api::inputStickerSetShortName>();
    s->short_name = std::move(short_name);
    return s;
}

inline std::shared_ptr<api::IInputStickerSetItem> sticker_item(
    std::shared_ptr<api::IInputDocument> doc,
    std::string emoji,
    const std::optional<std::string>& keywords = std::nullopt,
    std::shared_ptr<api::IMaskCoords> mask_coords = nullptr) {
    auto item = std::make_shared<api::inputStickerSetItem>();
    item->document = std::move(doc);
    item->emoji = std::move(emoji);
    item->keywords = keywords;
    if (mask_coords) item->mask_coords = std::move(mask_coords);
    return item;
}

inline std::shared_ptr<api::IInputStickerSetItem> sticker_item(
    const std::shared_ptr<api::IDocument>& doc,
    std::string emoji,
    const std::optional<std::string>& keywords = std::nullopt,
    std::shared_ptr<api::IMaskCoords> mask_coords = nullptr) {
    return sticker_item(
        input_document(doc), std::move(emoji), keywords, std::move(mask_coords));
}

inline std::shared_ptr<api::IPhoneCallProtocol> call_protocol(
    int32_t min_layer = 65,
    int32_t max_layer = 92,
    bool udp_p2p = true,
    bool udp_reflector = true,
    std::vector<std::string> library_versions = {"4.0.0"}) {
    auto p = std::make_shared<api::phoneCallProtocol>();
    p->udp_p2p = udp_p2p;
    p->udp_reflector = udp_reflector;
    p->min_layer = min_layer;
    p->max_layer = max_layer;
    p->library_versions = std::move(library_versions);
    return p;
}

inline std::shared_ptr<api::IReportReason> report_spam() {
    return std::make_shared<api::inputReportReasonSpam>();
}
inline std::shared_ptr<api::IReportReason> report_violence() {
    return std::make_shared<api::inputReportReasonViolence>();
}
inline std::shared_ptr<api::IReportReason> report_pornography() {
    return std::make_shared<api::inputReportReasonPornography>();
}
inline std::shared_ptr<api::IReportReason> report_child_abuse() {
    return std::make_shared<api::inputReportReasonChildAbuse>();
}
inline std::shared_ptr<api::IReportReason> report_copyright() {
    return std::make_shared<api::inputReportReasonCopyright>();
}
inline std::shared_ptr<api::IReportReason> report_fake() {
    return std::make_shared<api::inputReportReasonFake>();
}
inline std::shared_ptr<api::IReportReason> report_illegal_drugs() {
    return std::make_shared<api::inputReportReasonIllegalDrugs>();
}
inline std::shared_ptr<api::IReportReason> report_personal_details() {
    return std::make_shared<api::inputReportReasonPersonalDetails>();
}
inline std::shared_ptr<api::IReportReason> report_other() {
    return std::make_shared<api::inputReportReasonOther>();
}

inline std::shared_ptr<api::IInputBusinessChatLink> business_chat_link(
    std::string message,
    const std::optional<std::string>& title = std::nullopt,
    std::optional<std::vector<std::shared_ptr<api::IMessageEntity>>> entities = std::nullopt) {
    auto b = std::make_shared<api::inputBusinessChatLink>();
    b->message = std::move(message);
    b->title = title;
    b->entities = std::move(entities);
    return b;
}

} // namespace auragram::tl
