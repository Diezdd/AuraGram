#pragma once

// Auto-generated typed Telegram Layer 237 RPC facades
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace auragram::api {

class account_api {
public:
    explicit account_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<bool> registerDevice(const ::auragram::api::account_registerDevice& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> unregisterDevice(const ::auragram::api::account_unregisterDevice& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> updateNotifySettings(const ::auragram::api::account_updateNotifySettings& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IPeerNotifySettings>> getNotifySettings(const ::auragram::api::account_getNotifySettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IPeerNotifySettings>(req);
    }
    ::boost::asio::awaitable<bool> resetNotifySettings(const ::auragram::api::account_resetNotifySettings& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUser>> updateProfile(const ::auragram::api::account_updateProfile& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUser>(req);
    }
    ::boost::asio::awaitable<bool> updateStatus(const ::auragram::api::account_updateStatus& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_WallPapers>> getWallPapers(const ::auragram::api::account_getWallPapers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_WallPapers>(req);
    }
    ::boost::asio::awaitable<bool> reportPeer(const ::auragram::api::account_reportPeer& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> checkUsername(const ::auragram::api::account_checkUsername& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUser>> updateUsername(const ::auragram::api::account_updateUsername& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUser>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_PrivacyRules>> getPrivacy(const ::auragram::api::account_getPrivacy& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_PrivacyRules>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_PrivacyRules>> setPrivacy(const ::auragram::api::account_setPrivacy& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_PrivacyRules>(req);
    }
    ::boost::asio::awaitable<bool> deleteAccount(const ::auragram::api::account_deleteAccount& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IAccountDaysTTL>> getAccountTTL(const ::auragram::api::account_getAccountTTL& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IAccountDaysTTL>(req);
    }
    ::boost::asio::awaitable<bool> setAccountTTL(const ::auragram::api::account_setAccountTTL& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_SentCode>> sendChangePhoneCode(const ::auragram::api::account_sendChangePhoneCode& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_SentCode>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUser>> changePhone(const ::auragram::api::account_changePhone& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUser>(req);
    }
    ::boost::asio::awaitable<bool> updateDeviceLocked(const ::auragram::api::account_updateDeviceLocked& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_Authorizations>> getAuthorizations(const ::auragram::api::account_getAuthorizations& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_Authorizations>(req);
    }
    ::boost::asio::awaitable<bool> resetAuthorization(const ::auragram::api::account_resetAuthorization& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_Password>> getPassword(const ::auragram::api::account_getPassword& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_Password>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_PasswordSettings>> getPasswordSettings(const ::auragram::api::account_getPasswordSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_PasswordSettings>(req);
    }
    ::boost::asio::awaitable<bool> updatePasswordSettings(const ::auragram::api::account_updatePasswordSettings& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_SentCode>> sendConfirmPhoneCode(const ::auragram::api::account_sendConfirmPhoneCode& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_SentCode>(req);
    }
    ::boost::asio::awaitable<bool> confirmPhone(const ::auragram::api::account_confirmPhone& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_TmpPassword>> getTmpPassword(const ::auragram::api::account_getTmpPassword& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_TmpPassword>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_WebAuthorizations>> getWebAuthorizations(const ::auragram::api::account_getWebAuthorizations& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_WebAuthorizations>(req);
    }
    ::boost::asio::awaitable<bool> resetWebAuthorization(const ::auragram::api::account_resetWebAuthorization& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> resetWebAuthorizations(const ::auragram::api::account_resetWebAuthorizations& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::ISecureValue>>> getAllSecureValues(const ::auragram::api::account_getAllSecureValues& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::ISecureValue>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::ISecureValue>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::ISecureValue>>> getSecureValue(const ::auragram::api::account_getSecureValue& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::ISecureValue>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::ISecureValue>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ISecureValue>> saveSecureValue(const ::auragram::api::account_saveSecureValue& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ISecureValue>(req);
    }
    ::boost::asio::awaitable<bool> deleteSecureValue(const ::auragram::api::account_deleteSecureValue& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_AuthorizationForm>> getAuthorizationForm(const ::auragram::api::account_getAuthorizationForm& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_AuthorizationForm>(req);
    }
    ::boost::asio::awaitable<bool> acceptAuthorization(const ::auragram::api::account_acceptAuthorization& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_SentCode>> sendVerifyPhoneCode(const ::auragram::api::account_sendVerifyPhoneCode& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_SentCode>(req);
    }
    ::boost::asio::awaitable<bool> verifyPhone(const ::auragram::api::account_verifyPhone& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_SentEmailCode>> sendVerifyEmailCode(const ::auragram::api::account_sendVerifyEmailCode& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_SentEmailCode>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_EmailVerified>> verifyEmail(const ::auragram::api::account_verifyEmail& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_EmailVerified>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_Takeout>> initTakeoutSession(const ::auragram::api::account_initTakeoutSession& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_Takeout>(req);
    }
    ::boost::asio::awaitable<bool> finishTakeoutSession(const ::auragram::api::account_finishTakeoutSession& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> confirmPasswordEmail(const ::auragram::api::account_confirmPasswordEmail& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> resendPasswordEmail(const ::auragram::api::account_resendPasswordEmail& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> cancelPasswordEmail(const ::auragram::api::account_cancelPasswordEmail& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> getContactSignUpNotification(const ::auragram::api::account_getContactSignUpNotification& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> setContactSignUpNotification(const ::auragram::api::account_setContactSignUpNotification& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getNotifyExceptions(const ::auragram::api::account_getNotifyExceptions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWallPaper>> getWallPaper(const ::auragram::api::account_getWallPaper& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWallPaper>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWallPaper>> uploadWallPaper(const ::auragram::api::account_uploadWallPaper& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWallPaper>(req);
    }
    ::boost::asio::awaitable<bool> saveWallPaper(const ::auragram::api::account_saveWallPaper& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> installWallPaper(const ::auragram::api::account_installWallPaper& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> resetWallPapers(const ::auragram::api::account_resetWallPapers& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_AutoDownloadSettings>> getAutoDownloadSettings(const ::auragram::api::account_getAutoDownloadSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_AutoDownloadSettings>(req);
    }
    ::boost::asio::awaitable<bool> saveAutoDownloadSettings(const ::auragram::api::account_saveAutoDownloadSettings& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IDocument>> uploadTheme(const ::auragram::api::account_uploadTheme& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IDocument>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITheme>> createTheme(const ::auragram::api::account_createTheme& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ITheme>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITheme>> updateTheme(const ::auragram::api::account_updateTheme& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ITheme>(req);
    }
    ::boost::asio::awaitable<bool> saveTheme(const ::auragram::api::account_saveTheme& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> installTheme(const ::auragram::api::account_installTheme& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITheme>> getTheme(const ::auragram::api::account_getTheme& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ITheme>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_Themes>> getThemes(const ::auragram::api::account_getThemes& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_Themes>(req);
    }
    ::boost::asio::awaitable<bool> setContentSettings(const ::auragram::api::account_setContentSettings& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_ContentSettings>> getContentSettings(const ::auragram::api::account_getContentSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_ContentSettings>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IWallPaper>>> getMultiWallPapers(const ::auragram::api::account_getMultiWallPapers& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IWallPaper>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IWallPaper>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IGlobalPrivacySettings>> getGlobalPrivacySettings(const ::auragram::api::account_getGlobalPrivacySettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IGlobalPrivacySettings>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IGlobalPrivacySettings>> setGlobalPrivacySettings(const ::auragram::api::account_setGlobalPrivacySettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IGlobalPrivacySettings>(req);
    }
    ::boost::asio::awaitable<bool> reportProfilePhoto(const ::auragram::api::account_reportProfilePhoto& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_ResetPasswordResult>> resetPassword(const ::auragram::api::account_resetPassword& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_ResetPasswordResult>(req);
    }
    ::boost::asio::awaitable<bool> declinePasswordReset(const ::auragram::api::account_declinePasswordReset& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_Themes>> getChatThemes(const ::auragram::api::account_getChatThemes& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_Themes>(req);
    }
    ::boost::asio::awaitable<bool> setAuthorizationTTL(const ::auragram::api::account_setAuthorizationTTL& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> changeAuthorizationSettings(const ::auragram::api::account_changeAuthorizationSettings& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_SavedRingtones>> getSavedRingtones(const ::auragram::api::account_getSavedRingtones& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_SavedRingtones>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_SavedRingtone>> saveRingtone(const ::auragram::api::account_saveRingtone& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_SavedRingtone>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IDocument>> uploadRingtone(const ::auragram::api::account_uploadRingtone& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IDocument>(req);
    }
    ::boost::asio::awaitable<bool> updateEmojiStatus(const ::auragram::api::account_updateEmojiStatus& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_EmojiStatuses>> getDefaultEmojiStatuses(const ::auragram::api::account_getDefaultEmojiStatuses& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_EmojiStatuses>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_EmojiStatuses>> getRecentEmojiStatuses(const ::auragram::api::account_getRecentEmojiStatuses& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_EmojiStatuses>(req);
    }
    ::boost::asio::awaitable<bool> clearRecentEmojiStatuses(const ::auragram::api::account_clearRecentEmojiStatuses& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> reorderUsernames(const ::auragram::api::account_reorderUsernames& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> toggleUsername(const ::auragram::api::account_toggleUsername& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IEmojiList>> getDefaultProfilePhotoEmojis(const ::auragram::api::account_getDefaultProfilePhotoEmojis& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IEmojiList>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IEmojiList>> getDefaultGroupPhotoEmojis(const ::auragram::api::account_getDefaultGroupPhotoEmojis& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IEmojiList>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_AutoSaveSettings>> getAutoSaveSettings(const ::auragram::api::account_getAutoSaveSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_AutoSaveSettings>(req);
    }
    ::boost::asio::awaitable<bool> saveAutoSaveSettings(const ::auragram::api::account_saveAutoSaveSettings& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> deleteAutoSaveExceptions(const ::auragram::api::account_deleteAutoSaveExceptions& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> invalidateSignInCodes(const ::auragram::api::account_invalidateSignInCodes& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> updateColor(const ::auragram::api::account_updateColor& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IEmojiList>> getDefaultBackgroundEmojis(const ::auragram::api::account_getDefaultBackgroundEmojis& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IEmojiList>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_EmojiStatuses>> getChannelDefaultEmojiStatuses(const ::auragram::api::account_getChannelDefaultEmojiStatuses& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_EmojiStatuses>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IEmojiList>> getChannelRestrictedStatusEmojis(const ::auragram::api::account_getChannelRestrictedStatusEmojis& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IEmojiList>(req);
    }
    ::boost::asio::awaitable<bool> updateBusinessWorkHours(const ::auragram::api::account_updateBusinessWorkHours& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> updateBusinessLocation(const ::auragram::api::account_updateBusinessLocation& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> updateBusinessGreetingMessage(const ::auragram::api::account_updateBusinessGreetingMessage& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> updateBusinessAwayMessage(const ::auragram::api::account_updateBusinessAwayMessage& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> updateConnectedBot(const ::auragram::api::account_updateConnectedBot& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_ConnectedBots>> getConnectedBots(const ::auragram::api::account_getConnectedBots& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_ConnectedBots>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getBotBusinessConnection(const ::auragram::api::account_getBotBusinessConnection& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> updateBusinessIntro(const ::auragram::api::account_updateBusinessIntro& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> toggleConnectedBotPaused(const ::auragram::api::account_toggleConnectedBotPaused& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> disablePeerConnectedBot(const ::auragram::api::account_disablePeerConnectedBot& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> updateBirthday(const ::auragram::api::account_updateBirthday& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IBusinessChatLink>> createBusinessChatLink(const ::auragram::api::account_createBusinessChatLink& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IBusinessChatLink>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IBusinessChatLink>> editBusinessChatLink(const ::auragram::api::account_editBusinessChatLink& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IBusinessChatLink>(req);
    }
    ::boost::asio::awaitable<bool> deleteBusinessChatLink(const ::auragram::api::account_deleteBusinessChatLink& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_BusinessChatLinks>> getBusinessChatLinks(const ::auragram::api::account_getBusinessChatLinks& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_BusinessChatLinks>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_ResolvedBusinessChatLinks>> resolveBusinessChatLink(const ::auragram::api::account_resolveBusinessChatLink& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_ResolvedBusinessChatLinks>(req);
    }
    ::boost::asio::awaitable<bool> updatePersonalChannel(const ::auragram::api::account_updatePersonalChannel& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> toggleSponsoredMessages(const ::auragram::api::account_toggleSponsoredMessages& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IReactionsNotifySettings>> getReactionsNotifySettings(const ::auragram::api::account_getReactionsNotifySettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IReactionsNotifySettings>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IReactionsNotifySettings>> setReactionsNotifySettings(const ::auragram::api::account_setReactionsNotifySettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IReactionsNotifySettings>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_EmojiStatuses>> getCollectibleEmojiStatuses(const ::auragram::api::account_getCollectibleEmojiStatuses& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_EmojiStatuses>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_PaidMessagesRevenue>> getPaidMessagesRevenue(const ::auragram::api::account_getPaidMessagesRevenue& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_PaidMessagesRevenue>(req);
    }
    ::boost::asio::awaitable<bool> toggleNoPaidMessagesException(const ::auragram::api::account_toggleNoPaidMessagesException& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> setMainProfileTab(const ::auragram::api::account_setMainProfileTab& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> saveMusic(const ::auragram::api::account_saveMusic& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_SavedMusicIds>> getSavedMusicIds(const ::auragram::api::account_getSavedMusicIds& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_SavedMusicIds>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_ChatThemes>> getUniqueGiftChatThemes(const ::auragram::api::account_getUniqueGiftChatThemes& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_ChatThemes>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_PasskeyRegistrationOptions>> initPasskeyRegistration(const ::auragram::api::account_initPasskeyRegistration& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_PasskeyRegistrationOptions>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IPasskey>> registerPasskey(const ::auragram::api::account_registerPasskey& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IPasskey>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_Passkeys>> getPasskeys(const ::auragram::api::account_getPasskeys& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_Passkeys>(req);
    }
    ::boost::asio::awaitable<bool> deletePasskey(const ::auragram::api::account_deletePasskey& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> confirmBotConnection(const ::auragram::api::account_confirmBotConnection& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_WebBrowserSettings>> getWebBrowserSettings(const ::auragram::api::account_getWebBrowserSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_WebBrowserSettings>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_WebBrowserSettings>> updateWebBrowserSettings(const ::auragram::api::account_updateWebBrowserSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_WebBrowserSettings>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleWebBrowserSettingsException(const ::auragram::api::account_toggleWebBrowserSettingsException& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_WebBrowserSettings>> deleteWebBrowserSettingsExceptions(const ::auragram::api::account_deleteWebBrowserSettingsExceptions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_WebBrowserSettings>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_SentCode>> requestSimBind(const ::auragram::api::account_requestSimBind& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_SentCode>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> confirmSimBind(const ::auragram::api::account_confirmSimBind& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaccount_SimBindChallenge>> requestSimBindOutbound(const ::auragram::api::account_requestSimBindOutbound& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaccount_SimBindChallenge>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> confirmSimBindOutbound(const ::auragram::api::account_confirmSimBindOutbound& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getSimBindState(const ::auragram::api::account_getSimBindState& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> reportSimState(const ::auragram::api::account_reportSimState& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> reportSimBindDiagnostics(const ::auragram::api::account_reportSimBindDiagnostics& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class aicompose_api {
public:
    explicit aicompose_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IAiComposeTone>> createTone(const ::auragram::api::aicompose_createTone& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IAiComposeTone>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IAiComposeTone>> updateTone(const ::auragram::api::aicompose_updateTone& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IAiComposeTone>(req);
    }
    ::boost::asio::awaitable<bool> saveTone(const ::auragram::api::aicompose_saveTone& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> deleteTone(const ::auragram::api::aicompose_deleteTone& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaicompose_Tones>> getTone(const ::auragram::api::aicompose_getTone& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaicompose_Tones>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iaicompose_Tones>> getTones(const ::auragram::api::aicompose_getTones& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iaicompose_Tones>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IAiComposeToneExample>> getToneExample(const ::auragram::api::aicompose_getToneExample& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IAiComposeToneExample>(req);
    }
    ::boost::asio::awaitable<bool> setChatStyle(const ::auragram::api::aicompose_setChatStyle& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
private:
    ::auragram::TelegramClient& client_;
};

class auth_api {
public:
    explicit auth_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_SentCode>> sendCode(const ::auragram::api::auth_sendCode& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_SentCode>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_Authorization>> signUp(const ::auragram::api::auth_signUp& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_Authorization>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_Authorization>> signIn(const ::auragram::api::auth_signIn& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_Authorization>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_LoggedOut>> logOut(const ::auragram::api::auth_logOut& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_LoggedOut>(req);
    }
    ::boost::asio::awaitable<bool> resetAuthorizations(const ::auragram::api::auth_resetAuthorizations& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_ExportedAuthorization>> exportAuthorization(const ::auragram::api::auth_exportAuthorization& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_ExportedAuthorization>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_Authorization>> importAuthorization(const ::auragram::api::auth_importAuthorization& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_Authorization>(req);
    }
    ::boost::asio::awaitable<bool> bindTempAuthKey(const ::auragram::api::auth_bindTempAuthKey& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_Authorization>> importBotAuthorization(const ::auragram::api::auth_importBotAuthorization& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_Authorization>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_Authorization>> checkPassword(const ::auragram::api::auth_checkPassword& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_Authorization>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_PasswordRecovery>> requestPasswordRecovery(const ::auragram::api::auth_requestPasswordRecovery& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_PasswordRecovery>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_Authorization>> recoverPassword(const ::auragram::api::auth_recoverPassword& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_Authorization>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_SentCode>> resendCode(const ::auragram::api::auth_resendCode& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_SentCode>(req);
    }
    ::boost::asio::awaitable<bool> cancelCode(const ::auragram::api::auth_cancelCode& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> dropTempAuthKeys(const ::auragram::api::auth_dropTempAuthKeys& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_LoginToken>> exportLoginToken(const ::auragram::api::auth_exportLoginToken& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_LoginToken>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_LoginToken>> importLoginToken(const ::auragram::api::auth_importLoginToken& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_LoginToken>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IAuthorization>> acceptLoginToken(const ::auragram::api::auth_acceptLoginToken& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IAuthorization>(req);
    }
    ::boost::asio::awaitable<bool> checkRecoveryPassword(const ::auragram::api::auth_checkRecoveryPassword& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_Authorization>> importWebTokenAuthorization(const ::auragram::api::auth_importWebTokenAuthorization& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_Authorization>(req);
    }
    ::boost::asio::awaitable<bool> requestFirebaseSms(const ::auragram::api::auth_requestFirebaseSms& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_SentCode>> resetLoginEmail(const ::auragram::api::auth_resetLoginEmail& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_SentCode>(req);
    }
    ::boost::asio::awaitable<bool> reportMissingCode(const ::auragram::api::auth_reportMissingCode& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_SentCode>> checkPaidAuth(const ::auragram::api::auth_checkPaidAuth& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_SentCode>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_PasskeyLoginOptions>> initPasskeyLogin(const ::auragram::api::auth_initPasskeyLogin& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_PasskeyLoginOptions>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_Authorization>> finishPasskeyLogin(const ::auragram::api::auth_finishPasskeyLogin& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_Authorization>(req);
    }
    ::boost::asio::awaitable<bool> cancelWebTokenAuthorization(const ::auragram::api::auth_cancelWebTokenAuthorization& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_FirebasePnvIntent>> initFirebasePnvLogin(const ::auragram::api::auth_initFirebasePnvLogin& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_FirebasePnvIntent>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_Authorization>> finishFirebasePnvLogin(const ::auragram::api::auth_finishFirebasePnvLogin& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_Authorization>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iauth_Authorization>> firebasePnvSignUp(const ::auragram::api::auth_firebasePnvSignUp& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iauth_Authorization>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class bots_api {
public:
    explicit bots_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IDataJSON>> sendCustomRequest(const ::auragram::api::bots_sendCustomRequest& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IDataJSON>(req);
    }
    ::boost::asio::awaitable<bool> answerWebhookJSONQuery(const ::auragram::api::bots_answerWebhookJSONQuery& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> setBotCommands(const ::auragram::api::bots_setBotCommands& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> resetBotCommands(const ::auragram::api::bots_resetBotCommands& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IBotCommand>>> getBotCommands(const ::auragram::api::bots_getBotCommands& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IBotCommand>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IBotCommand>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<bool> setBotMenuButton(const ::auragram::api::bots_setBotMenuButton& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IBotMenuButton>> getBotMenuButton(const ::auragram::api::bots_getBotMenuButton& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IBotMenuButton>(req);
    }
    ::boost::asio::awaitable<bool> setBotBroadcastDefaultAdminRights(const ::auragram::api::bots_setBotBroadcastDefaultAdminRights& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> setBotGroupDefaultAdminRights(const ::auragram::api::bots_setBotGroupDefaultAdminRights& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> setBotInfo(const ::auragram::api::bots_setBotInfo& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ibots_BotInfo>> getBotInfo(const ::auragram::api::bots_getBotInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ibots_BotInfo>(req);
    }
    ::boost::asio::awaitable<bool> reorderUsernames(const ::auragram::api::bots_reorderUsernames& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> toggleUsername(const ::auragram::api::bots_toggleUsername& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> canSendMessage(const ::auragram::api::bots_canSendMessage& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> allowSendMessage(const ::auragram::api::bots_allowSendMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IDataJSON>> invokeWebViewCustomMethod(const ::auragram::api::bots_invokeWebViewCustomMethod& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IDataJSON>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ibots_PopularAppBots>> getPopularAppBots(const ::auragram::api::bots_getPopularAppBots& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ibots_PopularAppBots>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IBotPreviewMedia>> addPreviewMedia(const ::auragram::api::bots_addPreviewMedia& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IBotPreviewMedia>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IBotPreviewMedia>> editPreviewMedia(const ::auragram::api::bots_editPreviewMedia& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IBotPreviewMedia>(req);
    }
    ::boost::asio::awaitable<bool> deletePreviewMedia(const ::auragram::api::bots_deletePreviewMedia& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> reorderPreviewMedias(const ::auragram::api::bots_reorderPreviewMedias& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ibots_PreviewInfo>> getPreviewInfo(const ::auragram::api::bots_getPreviewInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ibots_PreviewInfo>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IBotPreviewMedia>>> getPreviewMedias(const ::auragram::api::bots_getPreviewMedias& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IBotPreviewMedia>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IBotPreviewMedia>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<bool> updateUserEmojiStatus(const ::auragram::api::bots_updateUserEmojiStatus& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> toggleUserEmojiStatusPermission(const ::auragram::api::bots_toggleUserEmojiStatusPermission& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> checkDownloadFileParams(const ::auragram::api::bots_checkDownloadFileParams& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IUser>>> getAdminedBots(const ::auragram::api::bots_getAdminedBots& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IUser>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IUser>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IStarRefProgram>> updateStarRefProgram(const ::auragram::api::bots_updateStarRefProgram& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IStarRefProgram>(req);
    }
    ::boost::asio::awaitable<bool> setCustomVerification(const ::auragram::api::bots_setCustomVerification& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iusers_Users>> getBotRecommendations(const ::auragram::api::bots_getBotRecommendations& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iusers_Users>(req);
    }
    ::boost::asio::awaitable<bool> checkUsername(const ::auragram::api::bots_checkUsername& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUser>> createBot(const ::auragram::api::bots_createBot& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUser>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ibots_ExportedBotToken>> exportBotToken(const ::auragram::api::bots_exportBotToken& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ibots_ExportedBotToken>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ibots_RequestedButton>> requestWebViewButton(const ::auragram::api::bots_requestWebViewButton& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ibots_RequestedButton>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IKeyboardButton>> getRequestedWebViewButton(const ::auragram::api::bots_getRequestedWebViewButton& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IKeyboardButton>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ibots_AccessSettings>> getAccessSettings(const ::auragram::api::bots_getAccessSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ibots_AccessSettings>(req);
    }
    ::boost::asio::awaitable<bool> editAccessSettings(const ::auragram::api::bots_editAccessSettings& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> setJoinChatResults(const ::auragram::api::bots_setJoinChatResults& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> addUsername(const ::auragram::api::bots_addUsername& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> removeUsername(const ::auragram::api::bots_removeUsername& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUser>> setBotSettings(const ::auragram::api::bots_setBotSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUser>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_BotWidgetQueryAnswer>> getProfileWidgetQueryAnswer(const ::auragram::api::bots_getProfileWidgetQueryAnswer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_BotWidgetQueryAnswer>(req);
    }
    ::boost::asio::awaitable<bool> editProfileWidgetData(const ::auragram::api::bots_editProfileWidgetData& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> editProfileWidgetChatData(const ::auragram::api::bots_editProfileWidgetChatData& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_WidgetPublicData>> getProfileWidgetPublicData(const ::auragram::api::bots_getProfileWidgetPublicData& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_WidgetPublicData>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class channels_api {
public:
    explicit channels_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<bool> readHistory(const ::auragram::api::channels_readHistory& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedMessages>> deleteMessages(const ::auragram::api::channels_deleteMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedMessages>(req);
    }
    ::boost::asio::awaitable<bool> reportSpam(const ::auragram::api::channels_reportSpam& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getMessages(const ::auragram::api::channels_getMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ichannels_ChannelParticipants>> getParticipants(const ::auragram::api::channels_getParticipants& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ichannels_ChannelParticipants>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ichannels_ChannelParticipant>> getParticipant(const ::auragram::api::channels_getParticipant& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ichannels_ChannelParticipant>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Chats>> getChannels(const ::auragram::api::channels_getChannels& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Chats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ChatFull>> getFullChannel(const ::auragram::api::channels_getFullChannel& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ChatFull>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> createChannel(const ::auragram::api::channels_createChannel& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editAdmin(const ::auragram::api::channels_editAdmin& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editTitle(const ::auragram::api::channels_editTitle& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editPhoto(const ::auragram::api::channels_editPhoto& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> checkUsername(const ::auragram::api::channels_checkUsername& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> updateUsername(const ::auragram::api::channels_updateUsername& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ChatInviteJoinResult>> joinChannel(const ::auragram::api::channels_joinChannel& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ChatInviteJoinResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> leaveChannel(const ::auragram::api::channels_leaveChannel& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_InvitedUsers>> inviteToChannel(const ::auragram::api::channels_inviteToChannel& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_InvitedUsers>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deleteChannel(const ::auragram::api::channels_deleteChannel& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IExportedMessageLink>> exportMessageLink(const ::auragram::api::channels_exportMessageLink& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IExportedMessageLink>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleSignatures(const ::auragram::api::channels_toggleSignatures& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Chats>> getAdminedPublicChannels(const ::auragram::api::channels_getAdminedPublicChannels& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Chats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editBanned(const ::auragram::api::channels_editBanned& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ichannels_AdminLogResults>> getAdminLog(const ::auragram::api::channels_getAdminLog& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ichannels_AdminLogResults>(req);
    }
    ::boost::asio::awaitable<bool> setStickers(const ::auragram::api::channels_setStickers& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> readMessageContents(const ::auragram::api::channels_readMessageContents& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deleteHistory(const ::auragram::api::channels_deleteHistory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> togglePreHistoryHidden(const ::auragram::api::channels_togglePreHistoryHidden& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Chats>> getLeftChannels(const ::auragram::api::channels_getLeftChannels& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Chats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Chats>> getGroupsForDiscussion(const ::auragram::api::channels_getGroupsForDiscussion& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Chats>(req);
    }
    ::boost::asio::awaitable<bool> setDiscussionGroup(const ::auragram::api::channels_setDiscussionGroup& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> editLocation(const ::auragram::api::channels_editLocation& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleSlowMode(const ::auragram::api::channels_toggleSlowMode& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_InactiveChats>> getInactiveChannels(const ::auragram::api::channels_getInactiveChannels& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_InactiveChats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> convertToGigagroup(const ::auragram::api::channels_convertToGigagroup& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ichannels_SendAsPeers>> getSendAs(const ::auragram::api::channels_getSendAs& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ichannels_SendAsPeers>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedHistory>> deleteParticipantHistory(const ::auragram::api::channels_deleteParticipantHistory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedHistory>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleJoinToSend(const ::auragram::api::channels_toggleJoinToSend& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleJoinRequest(const ::auragram::api::channels_toggleJoinRequest& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> reorderUsernames(const ::auragram::api::channels_reorderUsernames& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> toggleUsername(const ::auragram::api::channels_toggleUsername& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> deactivateAllUsernames(const ::auragram::api::channels_deactivateAllUsernames& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleForum(const ::auragram::api::channels_toggleForum& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleAntiSpam(const ::auragram::api::channels_toggleAntiSpam& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> reportAntiSpamFalsePositive(const ::auragram::api::channels_reportAntiSpamFalsePositive& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleParticipantsHidden(const ::auragram::api::channels_toggleParticipantsHidden& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> updateColor(const ::auragram::api::channels_updateColor& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleViewForumAsMessages(const ::auragram::api::channels_toggleViewForumAsMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Chats>> getChannelRecommendations(const ::auragram::api::channels_getChannelRecommendations& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Chats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> updateEmojiStatus(const ::auragram::api::channels_updateEmojiStatus& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> setBoostsToUnblockRestrictions(const ::auragram::api::channels_setBoostsToUnblockRestrictions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> setEmojiStickers(const ::auragram::api::channels_setEmojiStickers& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> restrictSponsoredMessages(const ::auragram::api::channels_restrictSponsoredMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> searchPosts(const ::auragram::api::channels_searchPosts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> updatePaidMessagesPrice(const ::auragram::api::channels_updatePaidMessagesPrice& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleAutotranslation(const ::auragram::api::channels_toggleAutotranslation& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUser>> getMessageAuthor(const ::auragram::api::channels_getMessageAuthor& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUser>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ISearchPostsFlood>> checkSearchPostsFlood(const ::auragram::api::channels_checkSearchPostsFlood& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ISearchPostsFlood>(req);
    }
    ::boost::asio::awaitable<bool> setMainProfileTab(const ::auragram::api::channels_setMainProfileTab& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editChannelNews(const ::auragram::api::channels_editChannelNews& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class chatlists_api {
public:
    explicit chatlists_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ichatlists_ExportedChatlistInvite>> exportChatlistInvite(const ::auragram::api::chatlists_exportChatlistInvite& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ichatlists_ExportedChatlistInvite>(req);
    }
    ::boost::asio::awaitable<bool> deleteExportedInvite(const ::auragram::api::chatlists_deleteExportedInvite& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IExportedChatlistInvite>> editExportedInvite(const ::auragram::api::chatlists_editExportedInvite& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IExportedChatlistInvite>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ichatlists_ExportedInvites>> getExportedInvites(const ::auragram::api::chatlists_getExportedInvites& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ichatlists_ExportedInvites>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ichatlists_ChatlistInvite>> checkChatlistInvite(const ::auragram::api::chatlists_checkChatlistInvite& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ichatlists_ChatlistInvite>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> joinChatlistInvite(const ::auragram::api::chatlists_joinChatlistInvite& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ichatlists_ChatlistUpdates>> getChatlistUpdates(const ::auragram::api::chatlists_getChatlistUpdates& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ichatlists_ChatlistUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> joinChatlistUpdates(const ::auragram::api::chatlists_joinChatlistUpdates& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> hideChatlistUpdates(const ::auragram::api::chatlists_hideChatlistUpdates& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IPeer>>> getLeaveChatlistSuggestions(const ::auragram::api::chatlists_getLeaveChatlistSuggestions& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IPeer>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IPeer>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> leaveChatlist(const ::auragram::api::chatlists_leaveChatlist& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class communities_api {
public:
    explicit communities_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> create(const ::auragram::api::communities_create& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> togglePeerLink(const ::auragram::api::communities_togglePeerLink& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Chats>> getJoinedCommunities(const ::auragram::api::communities_getJoinedCommunities& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Chats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleCommunityCollapsedInDialogs(const ::auragram::api::communities_toggleCommunityCollapsedInDialogs& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Icommunities_PeerLinkRequests>> getPeerLinkRequests(const ::auragram::api::communities_getPeerLinkRequests& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Icommunities_PeerLinkRequests>(req);
    }
    ::boost::asio::awaitable<bool> togglePeerLinkRequestApproval(const ::auragram::api::communities_togglePeerLinkRequestApproval& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> toggleAllPeerLinkRequestApproval(const ::auragram::api::communities_toggleAllPeerLinkRequestApproval& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> toggleParticipantBanned(const ::auragram::api::communities_toggleParticipantBanned& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Icommunities_ParticipantJoinedChats>> getParticipantJoinedChats(const ::auragram::api::communities_getParticipantJoinedChats& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Icommunities_ParticipantJoinedChats>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class contacts_api {
public:
    explicit contacts_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::vector<int32_t>> getContactIDs(const ::auragram::api::contacts_getContactIDs& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) throw std::runtime_error("Expected TL Vector");
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) throw std::runtime_error("TL Vector count out of bounds");
        std::vector<int32_t> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) out.push_back(r.read_int32());
        co_return out;
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IContactStatus>>> getStatuses(const ::auragram::api::contacts_getStatuses& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IContactStatus>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IContactStatus>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Icontacts_Contacts>> getContacts(const ::auragram::api::contacts_getContacts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Icontacts_Contacts>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Icontacts_ImportedContacts>> importContacts(const ::auragram::api::contacts_importContacts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Icontacts_ImportedContacts>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deleteContacts(const ::auragram::api::contacts_deleteContacts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> deleteByPhones(const ::auragram::api::contacts_deleteByPhones& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> block(const ::auragram::api::contacts_block& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> unblock(const ::auragram::api::contacts_unblock& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Icontacts_Blocked>> getBlocked(const ::auragram::api::contacts_getBlocked& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Icontacts_Blocked>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Icontacts_Found>> search(const ::auragram::api::contacts_search& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Icontacts_Found>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Icontacts_ResolvedPeer>> resolveUsername(const ::auragram::api::contacts_resolveUsername& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Icontacts_ResolvedPeer>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Icontacts_TopPeers>> getTopPeers(const ::auragram::api::contacts_getTopPeers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Icontacts_TopPeers>(req);
    }
    ::boost::asio::awaitable<bool> resetTopPeerRating(const ::auragram::api::contacts_resetTopPeerRating& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> resetSaved(const ::auragram::api::contacts_resetSaved& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::ISavedContact>>> getSaved(const ::auragram::api::contacts_getSaved& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::ISavedContact>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::ISavedContact>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<bool> toggleTopPeers(const ::auragram::api::contacts_toggleTopPeers& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> addContact(const ::auragram::api::contacts_addContact& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> acceptContact(const ::auragram::api::contacts_acceptContact& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getLocated(const ::auragram::api::contacts_getLocated& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> blockFromReplies(const ::auragram::api::contacts_blockFromReplies& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Icontacts_ResolvedPeer>> resolvePhone(const ::auragram::api::contacts_resolvePhone& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Icontacts_ResolvedPeer>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IExportedContactToken>> exportContactToken(const ::auragram::api::contacts_exportContactToken& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IExportedContactToken>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUser>> importContactToken(const ::auragram::api::contacts_importContactToken& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUser>(req);
    }
    ::boost::asio::awaitable<bool> editCloseFriends(const ::auragram::api::contacts_editCloseFriends& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> setBlocked(const ::auragram::api::contacts_setBlocked& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Icontacts_ContactBirthdays>> getBirthdays(const ::auragram::api::contacts_getBirthdays& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Icontacts_ContactBirthdays>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Icontacts_SponsoredPeers>> getSponsoredPeers(const ::auragram::api::contacts_getSponsoredPeers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Icontacts_SponsoredPeers>(req);
    }
    ::boost::asio::awaitable<bool> updateContactNote(const ::auragram::api::contacts_updateContactNote& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IExportedNoPaidMessagesToken>> exportNoPaidMessagesToken(const ::auragram::api::contacts_exportNoPaidMessagesToken& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IExportedNoPaidMessagesToken>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUser>> importNoPaidMessagesToken(const ::auragram::api::contacts_importNoPaidMessagesToken& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUser>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class ephemeral_api {
public:
    explicit ephemeral_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendMessage(const ::auragram::api::ephemeral_sendMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> deleteMessage(const ::auragram::api::ephemeral_deleteMessage& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IReportResult>> reportMessage(const ::auragram::api::ephemeral_reportMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IReportResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_BotCallbackAnswer>> getCallbackAnswer(const ::auragram::api::ephemeral_getCallbackAnswer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_BotCallbackAnswer>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editMessage(const ::auragram::api::ephemeral_editMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> deleteWelcomeMessage(const ::auragram::api::ephemeral_deleteWelcomeMessage& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> deleteAllWelcomeMessages(const ::auragram::api::ephemeral_deleteAllWelcomeMessages& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iephemeral_WelcomeMessages>> getWelcomeMessages(const ::auragram::api::ephemeral_getWelcomeMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iephemeral_WelcomeMessages>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class feed_api {
public:
    explicit feed_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ifeed_FeedMessages>> getFeed(const ::auragram::api::feed_getFeed& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ifeed_FeedMessages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> readFeed(const ::auragram::api::feed_readFeed& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ifeed_ForYouFeed>> getForYou(const ::auragram::api::feed_getForYou& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ifeed_ForYouFeed>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ifeed_InterestCategories>> getInterestCategories(const ::auragram::api::feed_getInterestCategories& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ifeed_InterestCategories>(req);
    }
    ::boost::asio::awaitable<bool> setInterestCategories(const ::auragram::api::feed_setInterestCategories& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> likePost(const ::auragram::api::feed_likePost& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> dislikePost(const ::auragram::api::feed_dislikePost& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SponsoredMessages>> getSponsoredMessages(const ::auragram::api::feed_getSponsoredMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SponsoredMessages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IFeedSettings>> getSettings(const ::auragram::api::feed_getSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IFeedSettings>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IFeedSettings>> setSelectedTab(const ::auragram::api::feed_setSelectedTab& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IFeedSettings>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IFeedSettings>> setExpandedView(const ::auragram::api::feed_setExpandedView& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IFeedSettings>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IFeedSettings>> setForYouSettings(const ::auragram::api::feed_setForYouSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IFeedSettings>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_TranslatedText>> translatePosts(const ::auragram::api::feed_translatePosts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_TranslatedText>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ifeed_HiddenChannels>> getHiddenChannels(const ::auragram::api::feed_getHiddenChannels& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ifeed_HiddenChannels>(req);
    }
    ::boost::asio::awaitable<bool> setChannelHidden(const ::auragram::api::feed_setChannelHidden& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
private:
    ::auragram::TelegramClient& client_;
};

class folders_api {
public:
    explicit folders_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editPeerFolders(const ::auragram::api::folders_editPeerFolders& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class fragment_api {
public:
    explicit fragment_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ifragment_CollectibleInfo>> getCollectibleInfo(const ::auragram::api::fragment_getCollectibleInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ifragment_CollectibleInfo>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class help_api {
public:
    explicit help_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IConfig>> getConfig(const ::auragram::api::help_getConfig& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IConfig>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::INearestDc>> getNearestDc(const ::auragram::api::help_getNearestDc& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::INearestDc>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_AppUpdate>> getAppUpdate(const ::auragram::api::help_getAppUpdate& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_AppUpdate>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_InviteText>> getInviteText(const ::auragram::api::help_getInviteText& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_InviteText>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_Support>> getSupport(const ::auragram::api::help_getSupport& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_Support>(req);
    }
    ::boost::asio::awaitable<bool> setBotUpdatesStatus(const ::auragram::api::help_setBotUpdatesStatus& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ICdnConfig>> getCdnConfig(const ::auragram::api::help_getCdnConfig& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ICdnConfig>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_RecentMeUrls>> getRecentMeUrls(const ::auragram::api::help_getRecentMeUrls& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_RecentMeUrls>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_TermsOfServiceUpdate>> getTermsOfServiceUpdate(const ::auragram::api::help_getTermsOfServiceUpdate& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_TermsOfServiceUpdate>(req);
    }
    ::boost::asio::awaitable<bool> acceptTermsOfService(const ::auragram::api::help_acceptTermsOfService& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_DeepLinkInfo>> getDeepLinkInfo(const ::auragram::api::help_getDeepLinkInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_DeepLinkInfo>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_AppConfig>> getAppConfig(const ::auragram::api::help_getAppConfig& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_AppConfig>(req);
    }
    ::boost::asio::awaitable<bool> saveAppLog(const ::auragram::api::help_saveAppLog& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_PassportConfig>> getPassportConfig(const ::auragram::api::help_getPassportConfig& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_PassportConfig>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_SupportName>> getSupportName(const ::auragram::api::help_getSupportName& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_SupportName>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_UserInfo>> getUserInfo(const ::auragram::api::help_getUserInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_UserInfo>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_UserInfo>> editUserInfo(const ::auragram::api::help_editUserInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_UserInfo>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_PromoData>> getPromoData(const ::auragram::api::help_getPromoData& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_PromoData>(req);
    }
    ::boost::asio::awaitable<bool> hidePromoData(const ::auragram::api::help_hidePromoData& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> dismissSuggestion(const ::auragram::api::help_dismissSuggestion& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_CountriesList>> getCountriesList(const ::auragram::api::help_getCountriesList& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_CountriesList>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_PremiumPromo>> getPremiumPromo(const ::auragram::api::help_getPremiumPromo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_PremiumPromo>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_PeerColors>> getPeerColors(const ::auragram::api::help_getPeerColors& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_PeerColors>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_PeerColors>> getPeerProfileColors(const ::auragram::api::help_getPeerProfileColors& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_PeerColors>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ihelp_TimezonesList>> getTimezonesList(const ::auragram::api::help_getTimezonesList& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ihelp_TimezonesList>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class langpack_api {
public:
    explicit langpack_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ILangPackDifference>> getLangPack(const ::auragram::api::langpack_getLangPack& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ILangPackDifference>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::ILangPackString>>> getStrings(const ::auragram::api::langpack_getStrings& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::ILangPackString>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::ILangPackString>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ILangPackDifference>> getDifference(const ::auragram::api::langpack_getDifference& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ILangPackDifference>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::ILangPackLanguage>>> getLanguages(const ::auragram::api::langpack_getLanguages& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::ILangPackLanguage>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::ILangPackLanguage>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ILangPackLanguage>> getLanguage(const ::auragram::api::langpack_getLanguage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ILangPackLanguage>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class messages_api {
public:
    explicit messages_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getMessages(const ::auragram::api::messages_getMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Dialogs>> getDialogs(const ::auragram::api::messages_getDialogs& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Dialogs>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getHistory(const ::auragram::api::messages_getHistory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> search(const ::auragram::api::messages_search& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedMessages>> readHistory(const ::auragram::api::messages_readHistory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedMessages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedHistory>> deleteHistory(const ::auragram::api::messages_deleteHistory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedHistory>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedMessages>> deleteMessages(const ::auragram::api::messages_deleteMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedMessages>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IReceivedNotifyMessage>>> receivedMessages(const ::auragram::api::messages_receivedMessages& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IReceivedNotifyMessage>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IReceivedNotifyMessage>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<bool> setTyping(const ::auragram::api::messages_setTyping& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendMessage(const ::auragram::api::messages_sendMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendMedia(const ::auragram::api::messages_sendMedia& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> forwardMessages(const ::auragram::api::messages_forwardMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> reportSpam(const ::auragram::api::messages_reportSpam& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_PeerSettings>> getPeerSettings(const ::auragram::api::messages_getPeerSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_PeerSettings>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IReportResult>> report(const ::auragram::api::messages_report& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IReportResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Chats>> getChats(const ::auragram::api::messages_getChats& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Chats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ChatFull>> getFullChat(const ::auragram::api::messages_getFullChat& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ChatFull>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editChatTitle(const ::auragram::api::messages_editChatTitle& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editChatPhoto(const ::auragram::api::messages_editChatPhoto& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_InvitedUsers>> addChatUser(const ::auragram::api::messages_addChatUser& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_InvitedUsers>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deleteChatUser(const ::auragram::api::messages_deleteChatUser& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_InvitedUsers>> createChat(const ::auragram::api::messages_createChat& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_InvitedUsers>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_DhConfig>> getDhConfig(const ::auragram::api::messages_getDhConfig& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_DhConfig>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IEncryptedChat>> requestEncryption(const ::auragram::api::messages_requestEncryption& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IEncryptedChat>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IEncryptedChat>> acceptEncryption(const ::auragram::api::messages_acceptEncryption& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IEncryptedChat>(req);
    }
    ::boost::asio::awaitable<bool> discardEncryption(const ::auragram::api::messages_discardEncryption& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> setEncryptedTyping(const ::auragram::api::messages_setEncryptedTyping& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> readEncryptedHistory(const ::auragram::api::messages_readEncryptedHistory& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SentEncryptedMessage>> sendEncrypted(const ::auragram::api::messages_sendEncrypted& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SentEncryptedMessage>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SentEncryptedMessage>> sendEncryptedFile(const ::auragram::api::messages_sendEncryptedFile& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SentEncryptedMessage>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SentEncryptedMessage>> sendEncryptedService(const ::auragram::api::messages_sendEncryptedService& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SentEncryptedMessage>(req);
    }
    ::boost::asio::awaitable<std::vector<int64_t>> receivedQueue(const ::auragram::api::messages_receivedQueue& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) throw std::runtime_error("Expected TL Vector");
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) throw std::runtime_error("TL Vector count out of bounds");
        std::vector<int64_t> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) out.push_back(r.read_int64());
        co_return out;
    }
    ::boost::asio::awaitable<bool> reportEncryptedSpam(const ::auragram::api::messages_reportEncryptedSpam& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedMessages>> readMessageContents(const ::auragram::api::messages_readMessageContents& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedMessages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Stickers>> getStickers(const ::auragram::api::messages_getStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Stickers>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AllStickers>> getAllStickers(const ::auragram::api::messages_getAllStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AllStickers>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_WebPagePreview>> getWebPagePreview(const ::auragram::api::messages_getWebPagePreview& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_WebPagePreview>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IExportedChatInvite>> exportChatInvite(const ::auragram::api::messages_exportChatInvite& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IExportedChatInvite>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IChatInvite>> checkChatInvite(const ::auragram::api::messages_checkChatInvite& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IChatInvite>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ChatInviteJoinResult>> importChatInvite(const ::auragram::api::messages_importChatInvite& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ChatInviteJoinResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_StickerSet>> getStickerSet(const ::auragram::api::messages_getStickerSet& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_StickerSet>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_StickerSetInstallResult>> installStickerSet(const ::auragram::api::messages_installStickerSet& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_StickerSetInstallResult>(req);
    }
    ::boost::asio::awaitable<bool> uninstallStickerSet(const ::auragram::api::messages_uninstallStickerSet& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> startBot(const ::auragram::api::messages_startBot& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_MessageViews>> getMessagesViews(const ::auragram::api::messages_getMessagesViews& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_MessageViews>(req);
    }
    ::boost::asio::awaitable<bool> editChatAdmin(const ::auragram::api::messages_editChatAdmin& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> migrateChat(const ::auragram::api::messages_migrateChat& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> searchGlobal(const ::auragram::api::messages_searchGlobal& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<bool> reorderStickerSets(const ::auragram::api::messages_reorderStickerSets& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IDocument>> getDocumentByHash(const ::auragram::api::messages_getDocumentByHash& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IDocument>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SavedGifs>> getSavedGifs(const ::auragram::api::messages_getSavedGifs& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SavedGifs>(req);
    }
    ::boost::asio::awaitable<bool> saveGif(const ::auragram::api::messages_saveGif& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_BotResults>> getInlineBotResults(const ::auragram::api::messages_getInlineBotResults& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_BotResults>(req);
    }
    ::boost::asio::awaitable<bool> setInlineBotResults(const ::auragram::api::messages_setInlineBotResults& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendInlineBotResult(const ::auragram::api::messages_sendInlineBotResult& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_MessageEditData>> getMessageEditData(const ::auragram::api::messages_getMessageEditData& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_MessageEditData>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editMessage(const ::auragram::api::messages_editMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> editInlineBotMessage(const ::auragram::api::messages_editInlineBotMessage& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_BotCallbackAnswer>> getBotCallbackAnswer(const ::auragram::api::messages_getBotCallbackAnswer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_BotCallbackAnswer>(req);
    }
    ::boost::asio::awaitable<bool> setBotCallbackAnswer(const ::auragram::api::messages_setBotCallbackAnswer& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_PeerDialogs>> getPeerDialogs(const ::auragram::api::messages_getPeerDialogs& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_PeerDialogs>(req);
    }
    ::boost::asio::awaitable<bool> saveDraft(const ::auragram::api::messages_saveDraft& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getAllDrafts(const ::auragram::api::messages_getAllDrafts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_FeaturedStickers>> getFeaturedStickers(const ::auragram::api::messages_getFeaturedStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_FeaturedStickers>(req);
    }
    ::boost::asio::awaitable<bool> readFeaturedStickers(const ::auragram::api::messages_readFeaturedStickers& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_RecentStickers>> getRecentStickers(const ::auragram::api::messages_getRecentStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_RecentStickers>(req);
    }
    ::boost::asio::awaitable<bool> saveRecentSticker(const ::auragram::api::messages_saveRecentSticker& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> clearRecentStickers(const ::auragram::api::messages_clearRecentStickers& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ArchivedStickers>> getArchivedStickers(const ::auragram::api::messages_getArchivedStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ArchivedStickers>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AllStickers>> getMaskStickers(const ::auragram::api::messages_getMaskStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AllStickers>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IStickerSetCovered>>> getAttachedStickers(const ::auragram::api::messages_getAttachedStickers& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IStickerSetCovered>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IStickerSetCovered>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> setGameScore(const ::auragram::api::messages_setGameScore& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> setInlineGameScore(const ::auragram::api::messages_setInlineGameScore& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_HighScores>> getGameHighScores(const ::auragram::api::messages_getGameHighScores& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_HighScores>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_HighScores>> getInlineGameHighScores(const ::auragram::api::messages_getInlineGameHighScores& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_HighScores>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Chats>> getCommonChats(const ::auragram::api::messages_getCommonChats& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Chats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_WebPage>> getWebPage(const ::auragram::api::messages_getWebPage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_WebPage>(req);
    }
    ::boost::asio::awaitable<bool> toggleDialogPin(const ::auragram::api::messages_toggleDialogPin& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> reorderPinnedDialogs(const ::auragram::api::messages_reorderPinnedDialogs& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_PeerDialogs>> getPinnedDialogs(const ::auragram::api::messages_getPinnedDialogs& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_PeerDialogs>(req);
    }
    ::boost::asio::awaitable<bool> setBotShippingResults(const ::auragram::api::messages_setBotShippingResults& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> setBotPrecheckoutResults(const ::auragram::api::messages_setBotPrecheckoutResults& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IMessageMedia>> uploadMedia(const ::auragram::api::messages_uploadMedia& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IMessageMedia>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendScreenshotNotification(const ::auragram::api::messages_sendScreenshotNotification& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_FavedStickers>> getFavedStickers(const ::auragram::api::messages_getFavedStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_FavedStickers>(req);
    }
    ::boost::asio::awaitable<bool> faveSticker(const ::auragram::api::messages_faveSticker& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getUnreadMentions(const ::auragram::api::messages_getUnreadMentions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedHistory>> readMentions(const ::auragram::api::messages_readMentions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedHistory>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getRecentLocations(const ::auragram::api::messages_getRecentLocations& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendMultiMedia(const ::auragram::api::messages_sendMultiMedia& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IEncryptedFile>> uploadEncryptedFile(const ::auragram::api::messages_uploadEncryptedFile& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IEncryptedFile>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_FoundStickerSets>> searchStickerSets(const ::auragram::api::messages_searchStickerSets& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_FoundStickerSets>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IMessageRange>>> getSplitRanges(const ::auragram::api::messages_getSplitRanges& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IMessageRange>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IMessageRange>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<bool> markDialogUnread(const ::auragram::api::messages_markDialogUnread& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IDialogPeer>>> getDialogUnreadMarks(const ::auragram::api::messages_getDialogUnreadMarks& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IDialogPeer>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IDialogPeer>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<bool> clearAllDrafts(const ::auragram::api::messages_clearAllDrafts& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> updatePinnedMessage(const ::auragram::api::messages_updatePinnedMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendVote(const ::auragram::api::messages_sendVote& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getPollResults(const ::auragram::api::messages_getPollResults& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IChatOnlines>> getOnlines(const ::auragram::api::messages_getOnlines& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IChatOnlines>(req);
    }
    ::boost::asio::awaitable<bool> editChatAbout(const ::auragram::api::messages_editChatAbout& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editChatDefaultBannedRights(const ::auragram::api::messages_editChatDefaultBannedRights& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IEmojiKeywordsDifference>> getEmojiKeywords(const ::auragram::api::messages_getEmojiKeywords& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IEmojiKeywordsDifference>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IEmojiKeywordsDifference>> getEmojiKeywordsDifference(const ::auragram::api::messages_getEmojiKeywordsDifference& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IEmojiKeywordsDifference>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IEmojiLanguage>>> getEmojiKeywordsLanguages(const ::auragram::api::messages_getEmojiKeywordsLanguages& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IEmojiLanguage>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IEmojiLanguage>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IEmojiURL>> getEmojiURL(const ::auragram::api::messages_getEmojiURL& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IEmojiURL>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::Imessages_SearchCounter>>> getSearchCounters(const ::auragram::api::messages_getSearchCounters& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::Imessages_SearchCounter>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::Imessages_SearchCounter>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUrlAuthResult>> requestUrlAuth(const ::auragram::api::messages_requestUrlAuth& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUrlAuthResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUrlAuthResult>> acceptUrlAuth(const ::auragram::api::messages_acceptUrlAuth& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUrlAuthResult>(req);
    }
    ::boost::asio::awaitable<bool> hidePeerSettingsBar(const ::auragram::api::messages_hidePeerSettingsBar& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getScheduledHistory(const ::auragram::api::messages_getScheduledHistory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getScheduledMessages(const ::auragram::api::messages_getScheduledMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendScheduledMessages(const ::auragram::api::messages_sendScheduledMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deleteScheduledMessages(const ::auragram::api::messages_deleteScheduledMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_VotesList>> getPollVotes(const ::auragram::api::messages_getPollVotes& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_VotesList>(req);
    }
    ::boost::asio::awaitable<bool> toggleStickerSets(const ::auragram::api::messages_toggleStickerSets& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_DialogFilters>> getDialogFilters(const ::auragram::api::messages_getDialogFilters& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_DialogFilters>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IDialogFilterSuggested>>> getSuggestedDialogFilters(const ::auragram::api::messages_getSuggestedDialogFilters& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IDialogFilterSuggested>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IDialogFilterSuggested>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<bool> updateDialogFilter(const ::auragram::api::messages_updateDialogFilter& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> updateDialogFiltersOrder(const ::auragram::api::messages_updateDialogFiltersOrder& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_FeaturedStickers>> getOldFeaturedStickers(const ::auragram::api::messages_getOldFeaturedStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_FeaturedStickers>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getReplies(const ::auragram::api::messages_getReplies& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_DiscussionMessage>> getDiscussionMessage(const ::auragram::api::messages_getDiscussionMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_DiscussionMessage>(req);
    }
    ::boost::asio::awaitable<bool> readDiscussion(const ::auragram::api::messages_readDiscussion& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedHistory>> unpinAllMessages(const ::auragram::api::messages_unpinAllMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedHistory>(req);
    }
    ::boost::asio::awaitable<bool> deleteChat(const ::auragram::api::messages_deleteChat& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedFoundMessages>> deletePhoneCallHistory(const ::auragram::api::messages_deletePhoneCallHistory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedFoundMessages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_HistoryImportParsed>> checkHistoryImport(const ::auragram::api::messages_checkHistoryImport& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_HistoryImportParsed>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_HistoryImport>> initHistoryImport(const ::auragram::api::messages_initHistoryImport& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_HistoryImport>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IMessageMedia>> uploadImportedMedia(const ::auragram::api::messages_uploadImportedMedia& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IMessageMedia>(req);
    }
    ::boost::asio::awaitable<bool> startHistoryImport(const ::auragram::api::messages_startHistoryImport& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ExportedChatInvites>> getExportedChatInvites(const ::auragram::api::messages_getExportedChatInvites& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ExportedChatInvites>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ExportedChatInvite>> getExportedChatInvite(const ::auragram::api::messages_getExportedChatInvite& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ExportedChatInvite>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ExportedChatInvite>> editExportedChatInvite(const ::auragram::api::messages_editExportedChatInvite& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ExportedChatInvite>(req);
    }
    ::boost::asio::awaitable<bool> deleteRevokedExportedChatInvites(const ::auragram::api::messages_deleteRevokedExportedChatInvites& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> deleteExportedChatInvite(const ::auragram::api::messages_deleteExportedChatInvite& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ChatAdminsWithInvites>> getAdminsWithInvites(const ::auragram::api::messages_getAdminsWithInvites& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ChatAdminsWithInvites>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ChatInviteImporters>> getChatInviteImporters(const ::auragram::api::messages_getChatInviteImporters& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ChatInviteImporters>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> setHistoryTTL(const ::auragram::api::messages_setHistoryTTL& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_CheckedHistoryImportPeer>> checkHistoryImportPeer(const ::auragram::api::messages_checkHistoryImportPeer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_CheckedHistoryImportPeer>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> setChatTheme(const ::auragram::api::messages_setChatTheme& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IReadParticipantDate>>> getMessageReadParticipants(const ::auragram::api::messages_getMessageReadParticipants& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IReadParticipantDate>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IReadParticipantDate>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SearchResultsCalendar>> getSearchResultsCalendar(const ::auragram::api::messages_getSearchResultsCalendar& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SearchResultsCalendar>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SearchResultsPositions>> getSearchResultsPositions(const ::auragram::api::messages_getSearchResultsPositions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SearchResultsPositions>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> hideChatJoinRequest(const ::auragram::api::messages_hideChatJoinRequest& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> hideAllChatJoinRequests(const ::auragram::api::messages_hideAllChatJoinRequests& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleNoForwards(const ::auragram::api::messages_toggleNoForwards& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> saveDefaultSendAs(const ::auragram::api::messages_saveDefaultSendAs& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendReaction(const ::auragram::api::messages_sendReaction& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getMessagesReactions(const ::auragram::api::messages_getMessagesReactions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_MessageReactionsList>> getMessageReactionsList(const ::auragram::api::messages_getMessageReactionsList& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_MessageReactionsList>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> setChatAvailableReactions(const ::auragram::api::messages_setChatAvailableReactions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AvailableReactions>> getAvailableReactions(const ::auragram::api::messages_getAvailableReactions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AvailableReactions>(req);
    }
    ::boost::asio::awaitable<bool> setDefaultReaction(const ::auragram::api::messages_setDefaultReaction& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_TranslatedText>> translateText(const ::auragram::api::messages_translateText& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_TranslatedText>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getUnreadReactions(const ::auragram::api::messages_getUnreadReactions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedHistory>> readReactions(const ::auragram::api::messages_readReactions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedHistory>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> searchSentMedia(const ::auragram::api::messages_searchSentMedia& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IAttachMenuBots>> getAttachMenuBots(const ::auragram::api::messages_getAttachMenuBots& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IAttachMenuBots>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IAttachMenuBotsBot>> getAttachMenuBot(const ::auragram::api::messages_getAttachMenuBot& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IAttachMenuBotsBot>(req);
    }
    ::boost::asio::awaitable<bool> toggleBotInAttachMenu(const ::auragram::api::messages_toggleBotInAttachMenu& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWebViewResult>> requestWebView(const ::auragram::api::messages_requestWebView& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWebViewResult>(req);
    }
    ::boost::asio::awaitable<bool> prolongWebView(const ::auragram::api::messages_prolongWebView& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWebViewResult>> requestSimpleWebView(const ::auragram::api::messages_requestSimpleWebView& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWebViewResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWebViewMessageSent>> sendWebViewResultMessage(const ::auragram::api::messages_sendWebViewResultMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWebViewMessageSent>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendWebViewData(const ::auragram::api::messages_sendWebViewData& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_TranscribedAudio>> transcribeAudio(const ::auragram::api::messages_transcribeAudio& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_TranscribedAudio>(req);
    }
    ::boost::asio::awaitable<bool> rateTranscribedAudio(const ::auragram::api::messages_rateTranscribedAudio& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IDocument>>> getCustomEmojiDocuments(const ::auragram::api::messages_getCustomEmojiDocuments& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IDocument>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IDocument>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AllStickers>> getEmojiStickers(const ::auragram::api::messages_getEmojiStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AllStickers>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_FeaturedStickers>> getFeaturedEmojiStickers(const ::auragram::api::messages_getFeaturedEmojiStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_FeaturedStickers>(req);
    }
    ::boost::asio::awaitable<bool> reportReaction(const ::auragram::api::messages_reportReaction& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Reactions>> getTopReactions(const ::auragram::api::messages_getTopReactions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Reactions>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Reactions>> getRecentReactions(const ::auragram::api::messages_getRecentReactions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Reactions>(req);
    }
    ::boost::asio::awaitable<bool> clearRecentReactions(const ::auragram::api::messages_clearRecentReactions& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getExtendedMedia(const ::auragram::api::messages_getExtendedMedia& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> setDefaultHistoryTTL(const ::auragram::api::messages_setDefaultHistoryTTL& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IDefaultHistoryTTL>> getDefaultHistoryTTL(const ::auragram::api::messages_getDefaultHistoryTTL& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IDefaultHistoryTTL>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendBotRequestedPeer(const ::auragram::api::messages_sendBotRequestedPeer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_EmojiGroups>> getEmojiGroups(const ::auragram::api::messages_getEmojiGroups& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_EmojiGroups>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_EmojiGroups>> getEmojiStatusGroups(const ::auragram::api::messages_getEmojiStatusGroups& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_EmojiGroups>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_EmojiGroups>> getEmojiProfilePhotoGroups(const ::auragram::api::messages_getEmojiProfilePhotoGroups& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_EmojiGroups>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IEmojiList>> searchCustomEmoji(const ::auragram::api::messages_searchCustomEmoji& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IEmojiList>(req);
    }
    ::boost::asio::awaitable<bool> togglePeerTranslations(const ::auragram::api::messages_togglePeerTranslations& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_BotApp>> getBotApp(const ::auragram::api::messages_getBotApp& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_BotApp>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWebViewResult>> requestAppWebView(const ::auragram::api::messages_requestAppWebView& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWebViewResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> setChatWallPaper(const ::auragram::api::messages_setChatWallPaper& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_FoundStickerSets>> searchEmojiStickerSets(const ::auragram::api::messages_searchEmojiStickerSets& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_FoundStickerSets>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SavedDialogs>> getSavedDialogs(const ::auragram::api::messages_getSavedDialogs& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SavedDialogs>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getSavedHistory(const ::auragram::api::messages_getSavedHistory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedHistory>> deleteSavedHistory(const ::auragram::api::messages_deleteSavedHistory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedHistory>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SavedDialogs>> getPinnedSavedDialogs(const ::auragram::api::messages_getPinnedSavedDialogs& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SavedDialogs>(req);
    }
    ::boost::asio::awaitable<bool> toggleSavedDialogPin(const ::auragram::api::messages_toggleSavedDialogPin& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> reorderPinnedSavedDialogs(const ::auragram::api::messages_reorderPinnedSavedDialogs& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SavedReactionTags>> getSavedReactionTags(const ::auragram::api::messages_getSavedReactionTags& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SavedReactionTags>(req);
    }
    ::boost::asio::awaitable<bool> updateSavedReactionTag(const ::auragram::api::messages_updateSavedReactionTag& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Reactions>> getDefaultTagReactions(const ::auragram::api::messages_getDefaultTagReactions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Reactions>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IOutboxReadDate>> getOutboxReadDate(const ::auragram::api::messages_getOutboxReadDate& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IOutboxReadDate>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_QuickReplies>> getQuickReplies(const ::auragram::api::messages_getQuickReplies& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_QuickReplies>(req);
    }
    ::boost::asio::awaitable<bool> reorderQuickReplies(const ::auragram::api::messages_reorderQuickReplies& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> checkQuickReplyShortcut(const ::auragram::api::messages_checkQuickReplyShortcut& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> editQuickReplyShortcut(const ::auragram::api::messages_editQuickReplyShortcut& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> deleteQuickReplyShortcut(const ::auragram::api::messages_deleteQuickReplyShortcut& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getQuickReplyMessages(const ::auragram::api::messages_getQuickReplyMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendQuickReplyMessages(const ::auragram::api::messages_sendQuickReplyMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deleteQuickReplyMessages(const ::auragram::api::messages_deleteQuickReplyMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> toggleDialogFilterTags(const ::auragram::api::messages_toggleDialogFilterTags& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_MyStickers>> getMyStickers(const ::auragram::api::messages_getMyStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_MyStickers>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_EmojiGroups>> getEmojiStickerGroups(const ::auragram::api::messages_getEmojiStickerGroups& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_EmojiGroups>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AvailableEffects>> getAvailableEffects(const ::auragram::api::messages_getAvailableEffects& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AvailableEffects>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editFactCheck(const ::auragram::api::messages_editFactCheck& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deleteFactCheck(const ::auragram::api::messages_deleteFactCheck& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IFactCheck>>> getFactCheck(const ::auragram::api::messages_getFactCheck& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IFactCheck>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IFactCheck>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWebViewResult>> requestMainWebView(const ::auragram::api::messages_requestMainWebView& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWebViewResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendPaidReaction(const ::auragram::api::messages_sendPaidReaction& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> togglePaidReactionPrivacy(const ::auragram::api::messages_togglePaidReactionPrivacy& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getPaidReactionPrivacy(const ::auragram::api::messages_getPaidReactionPrivacy& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> viewSponsoredMessage(const ::auragram::api::messages_viewSponsoredMessage& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> clickSponsoredMessage(const ::auragram::api::messages_clickSponsoredMessage& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ichannels_SponsoredMessageReportResult>> reportSponsoredMessage(const ::auragram::api::messages_reportSponsoredMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ichannels_SponsoredMessageReportResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SponsoredMessages>> getSponsoredMessages(const ::auragram::api::messages_getSponsoredMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SponsoredMessages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_BotPreparedInlineMessage>> savePreparedInlineMessage(const ::auragram::api::messages_savePreparedInlineMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_BotPreparedInlineMessage>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_PreparedInlineMessage>> getPreparedInlineMessage(const ::auragram::api::messages_getPreparedInlineMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_PreparedInlineMessage>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_FoundStickers>> searchStickers(const ::auragram::api::messages_searchStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_FoundStickers>(req);
    }
    ::boost::asio::awaitable<bool> reportMessagesDelivery(const ::auragram::api::messages_reportMessagesDelivery& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_SavedDialogs>> getSavedDialogsByID(const ::auragram::api::messages_getSavedDialogsByID& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_SavedDialogs>(req);
    }
    ::boost::asio::awaitable<bool> readSavedHistory(const ::auragram::api::messages_readSavedHistory& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleTodoCompleted(const ::auragram::api::messages_toggleTodoCompleted& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> appendTodoList(const ::auragram::api::messages_appendTodoList& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleSuggestedPostApproval(const ::auragram::api::messages_toggleSuggestedPostApproval& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ForumTopics>> getForumTopics(const ::auragram::api::messages_getForumTopics& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ForumTopics>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ForumTopics>> getForumTopicsByID(const ::auragram::api::messages_getForumTopicsByID& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ForumTopics>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editForumTopic(const ::auragram::api::messages_editForumTopic& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> updatePinnedForumTopic(const ::auragram::api::messages_updatePinnedForumTopic& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> reorderPinnedForumTopics(const ::auragram::api::messages_reorderPinnedForumTopics& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> createForumTopic(const ::auragram::api::messages_createForumTopic& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedHistory>> deleteTopicHistory(const ::auragram::api::messages_deleteTopicHistory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedHistory>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_EmojiGameInfo>> getEmojiGameInfo(const ::auragram::api::messages_getEmojiGameInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_EmojiGameInfo>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITextWithEntities>> summarizeText(const ::auragram::api::messages_summarizeText& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ITextWithEntities>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editChatCreator(const ::auragram::api::messages_editChatCreator& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUser>> getFutureChatCreatorAfterLeave(const ::auragram::api::messages_getFutureChatCreatorAfterLeave& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUser>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editChatParticipantRank(const ::auragram::api::messages_editChatParticipantRank& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> declineUrlAuth(const ::auragram::api::messages_declineUrlAuth& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> checkUrlAuthMatchCode(const ::auragram::api::messages_checkUrlAuthMatchCode& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ComposedMessageWithAI>> composeMessageWithAI(const ::auragram::api::messages_composeMessageWithAI& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ComposedMessageWithAI>(req);
    }
    ::boost::asio::awaitable<bool> reportReadMetrics(const ::auragram::api::messages_reportReadMetrics& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> reportMusicListen(const ::auragram::api::messages_reportMusicListen& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> addPollAnswer(const ::auragram::api::messages_addPollAnswer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deletePollAnswer(const ::auragram::api::messages_deletePollAnswer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getUnreadPollVotes(const ::auragram::api::messages_getUnreadPollVotes& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_AffectedHistory>> readPollVotes(const ::auragram::api::messages_readPollVotes& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_AffectedHistory>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IInputBotInlineMessageID>> setBotGuestChatResult(const ::auragram::api::messages_setBotGuestChatResult& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IInputBotInlineMessageID>(req);
    }
    ::boost::asio::awaitable<bool> deleteParticipantReactions(const ::auragram::api::messages_deleteParticipantReactions& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deleteParticipantReaction(const ::auragram::api::messages_deleteParticipantReaction& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getPersonalChannelHistory(const ::auragram::api::messages_getPersonalChannelHistory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Messages>> getRichMessage(const ::auragram::api::messages_getRichMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Messages>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_TranslatedRichMessage>> translateRichMessage(const ::auragram::api::messages_translateRichMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_TranslatedRichMessage>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_ComposedRichMessageWithAI>> composeRichMessageWithAI(const ::auragram::api::messages_composeRichMessageWithAI& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_ComposedRichMessageWithAI>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWebViewResult>> requestChatJoinWebView(const ::auragram::api::messages_requestChatJoinWebView& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWebViewResult>(req);
    }
    ::boost::asio::awaitable<bool> setShareTheme(const ::auragram::api::messages_setShareTheme& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IShareThemeBackdrops>> getShareThemeBackdrops(const ::auragram::api::messages_getShareThemeBackdrops& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IShareThemeBackdrops>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_BotWidgetQueryAnswer>> getBotWidgetQueryAnswer(const ::auragram::api::messages_getBotWidgetQueryAnswer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_BotWidgetQueryAnswer>(req);
    }
    ::boost::asio::awaitable<bool> setBotWidgetQueryAnswer(const ::auragram::api::messages_setBotWidgetQueryAnswer& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editMessageWidgetData(const ::auragram::api::messages_editMessageWidgetData& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> editInlineBotMessageWidgetData(const ::auragram::api::messages_editInlineBotMessageWidgetData& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> editWidgetData(const ::auragram::api::messages_editWidgetData& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_WidgetPublicData>> getWidgetPublicData(const ::auragram::api::messages_getWidgetPublicData& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_WidgetPublicData>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_TranscribedAudio>> transcribeAudioFile(const ::auragram::api::messages_transcribeAudioFile& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_TranscribedAudio>(req);
    }
    ::boost::asio::awaitable<std::vector<std::string>> getTranscriptionLangs(const ::auragram::api::messages_getTranscriptionLangs& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) throw std::runtime_error("Expected TL Vector");
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) throw std::runtime_error("TL Vector count out of bounds");
        std::vector<std::string> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) out.push_back(r.read_string());
        co_return out;
    }
    ::boost::asio::awaitable<bool> inviteUsersToBot(const ::auragram::api::messages_inviteUsersToBot& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::ITranscriptionModel>>> getTranscriptionModels(const ::auragram::api::messages_getTranscriptionModels& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::ITranscriptionModel>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::ITranscriptionModel>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<bool> reportFeedEvents(const ::auragram::api::messages_reportFeedEvents& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> reportNotSpam(const ::auragram::api::messages_reportNotSpam& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IVoipModel>>> getVoipModels(const ::auragram::api::messages_getVoipModels& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IVoipModel>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IVoipModel>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
private:
    ::auragram::TelegramClient& client_;
};

class payments_api {
public:
    explicit payments_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_PaymentForm>> getPaymentForm(const ::auragram::api::payments_getPaymentForm& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_PaymentForm>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_PaymentReceipt>> getPaymentReceipt(const ::auragram::api::payments_getPaymentReceipt& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_PaymentReceipt>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_ValidatedRequestedInfo>> validateRequestedInfo(const ::auragram::api::payments_validateRequestedInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_ValidatedRequestedInfo>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_PaymentResult>> sendPaymentForm(const ::auragram::api::payments_sendPaymentForm& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_PaymentResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_SavedInfo>> getSavedInfo(const ::auragram::api::payments_getSavedInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_SavedInfo>(req);
    }
    ::boost::asio::awaitable<bool> clearSavedInfo(const ::auragram::api::payments_clearSavedInfo& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_BankCardData>> getBankCardData(const ::auragram::api::payments_getBankCardData& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_BankCardData>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_ExportedInvoice>> exportInvoice(const ::auragram::api::payments_exportInvoice& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_ExportedInvoice>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> assignAppStoreTransaction(const ::auragram::api::payments_assignAppStoreTransaction& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> assignPlayMarketTransaction(const ::auragram::api::payments_assignPlayMarketTransaction& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IPremiumGiftCodeOption>>> getPremiumGiftCodeOptions(const ::auragram::api::payments_getPremiumGiftCodeOptions& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IPremiumGiftCodeOption>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IPremiumGiftCodeOption>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_CheckedGiftCode>> checkGiftCode(const ::auragram::api::payments_checkGiftCode& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_CheckedGiftCode>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> applyGiftCode(const ::auragram::api::payments_applyGiftCode& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_GiveawayInfo>> getGiveawayInfo(const ::auragram::api::payments_getGiveawayInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_GiveawayInfo>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> launchPrepaidGiveaway(const ::auragram::api::payments_launchPrepaidGiveaway& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IStarsTopupOption>>> getStarsTopupOptions(const ::auragram::api::payments_getStarsTopupOptions& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IStarsTopupOption>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IStarsTopupOption>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarsStatus>> getStarsStatus(const ::auragram::api::payments_getStarsStatus& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarsStatus>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarsStatus>> getStarsTransactions(const ::auragram::api::payments_getStarsTransactions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarsStatus>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_PaymentResult>> sendStarsForm(const ::auragram::api::payments_sendStarsForm& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_PaymentResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> refundStarsCharge(const ::auragram::api::payments_refundStarsCharge& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarsRevenueStats>> getStarsRevenueStats(const ::auragram::api::payments_getStarsRevenueStats& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarsRevenueStats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarsRevenueWithdrawalUrl>> getStarsRevenueWithdrawalUrl(const ::auragram::api::payments_getStarsRevenueWithdrawalUrl& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarsRevenueWithdrawalUrl>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarsRevenueAdsAccountUrl>> getStarsRevenueAdsAccountUrl(const ::auragram::api::payments_getStarsRevenueAdsAccountUrl& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarsRevenueAdsAccountUrl>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarsStatus>> getStarsTransactionsByID(const ::auragram::api::payments_getStarsTransactionsByID& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarsStatus>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IStarsGiftOption>>> getStarsGiftOptions(const ::auragram::api::payments_getStarsGiftOptions& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IStarsGiftOption>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IStarsGiftOption>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarsStatus>> getStarsSubscriptions(const ::auragram::api::payments_getStarsSubscriptions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarsStatus>(req);
    }
    ::boost::asio::awaitable<bool> changeStarsSubscription(const ::auragram::api::payments_changeStarsSubscription& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> fulfillStarsSubscription(const ::auragram::api::payments_fulfillStarsSubscription& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IStarsGiveawayOption>>> getStarsGiveawayOptions(const ::auragram::api::payments_getStarsGiveawayOptions& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IStarsGiveawayOption>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IStarsGiveawayOption>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGifts>> getStarGifts(const ::auragram::api::payments_getStarGifts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGifts>(req);
    }
    ::boost::asio::awaitable<bool> saveStarGift(const ::auragram::api::payments_saveStarGift& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> convertStarGift(const ::auragram::api::payments_convertStarGift& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> botCancelStarsSubscription(const ::auragram::api::payments_botCancelStarsSubscription& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_ConnectedStarRefBots>> getConnectedStarRefBots(const ::auragram::api::payments_getConnectedStarRefBots& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_ConnectedStarRefBots>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_ConnectedStarRefBots>> getConnectedStarRefBot(const ::auragram::api::payments_getConnectedStarRefBot& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_ConnectedStarRefBots>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_SuggestedStarRefBots>> getSuggestedStarRefBots(const ::auragram::api::payments_getSuggestedStarRefBots& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_SuggestedStarRefBots>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_ConnectedStarRefBots>> connectStarRefBot(const ::auragram::api::payments_connectStarRefBot& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_ConnectedStarRefBots>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_ConnectedStarRefBots>> editConnectedStarRefBot(const ::auragram::api::payments_editConnectedStarRefBot& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_ConnectedStarRefBots>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftUpgradePreview>> getStarGiftUpgradePreview(const ::auragram::api::payments_getStarGiftUpgradePreview& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftUpgradePreview>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> upgradeStarGift(const ::auragram::api::payments_upgradeStarGift& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> transferStarGift(const ::auragram::api::payments_transferStarGift& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_UniqueStarGift>> getUniqueStarGift(const ::auragram::api::payments_getUniqueStarGift& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_UniqueStarGift>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_SavedStarGifts>> getSavedStarGifts(const ::auragram::api::payments_getSavedStarGifts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_SavedStarGifts>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_SavedStarGifts>> getSavedStarGift(const ::auragram::api::payments_getSavedStarGift& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_SavedStarGifts>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftWithdrawalUrl>> getStarGiftWithdrawalUrl(const ::auragram::api::payments_getStarGiftWithdrawalUrl& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftWithdrawalUrl>(req);
    }
    ::boost::asio::awaitable<bool> toggleChatStarGiftNotifications(const ::auragram::api::payments_toggleChatStarGiftNotifications& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> toggleStarGiftsPinnedToTop(const ::auragram::api::payments_toggleStarGiftsPinnedToTop& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> canPurchaseStore(const ::auragram::api::payments_canPurchaseStore& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_ResaleStarGifts>> getResaleStarGifts(const ::auragram::api::payments_getResaleStarGifts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_ResaleStarGifts>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> updateStarGiftPrice(const ::auragram::api::payments_updateStarGiftPrice& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IStarGiftCollection>> createStarGiftCollection(const ::auragram::api::payments_createStarGiftCollection& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IStarGiftCollection>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IStarGiftCollection>> updateStarGiftCollection(const ::auragram::api::payments_updateStarGiftCollection& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IStarGiftCollection>(req);
    }
    ::boost::asio::awaitable<bool> reorderStarGiftCollections(const ::auragram::api::payments_reorderStarGiftCollections& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> deleteStarGiftCollection(const ::auragram::api::payments_deleteStarGiftCollection& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftCollections>> getStarGiftCollections(const ::auragram::api::payments_getStarGiftCollections& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftCollections>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_UniqueStarGiftValueInfo>> getUniqueStarGiftValueInfo(const ::auragram::api::payments_getUniqueStarGiftValueInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_UniqueStarGiftValueInfo>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_CheckCanSendGiftResult>> checkCanSendGift(const ::auragram::api::payments_checkCanSendGift& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_CheckCanSendGiftResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftAuctionState>> getStarGiftAuctionState(const ::auragram::api::payments_getStarGiftAuctionState& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftAuctionState>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftAuctionAcquiredGifts>> getStarGiftAuctionAcquiredGifts(const ::auragram::api::payments_getStarGiftAuctionAcquiredGifts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftAuctionAcquiredGifts>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftActiveAuctions>> getStarGiftActiveAuctions(const ::auragram::api::payments_getStarGiftActiveAuctions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftActiveAuctions>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> resolveStarGiftOffer(const ::auragram::api::payments_resolveStarGiftOffer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendStarGiftOffer(const ::auragram::api::payments_sendStarGiftOffer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftUpgradeAttributes>> getStarGiftUpgradeAttributes(const ::auragram::api::payments_getStarGiftUpgradeAttributes& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftUpgradeAttributes>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_SavedStarGifts>> getCraftStarGifts(const ::auragram::api::payments_getCraftStarGifts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_SavedStarGifts>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> craftStarGift(const ::auragram::api::payments_craftStarGift& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_CurrencyRates>> getCurrencyRates(const ::auragram::api::payments_getCurrencyRates& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_CurrencyRates>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IOnrampProviderInfo>>> getOnrampProviders(const ::auragram::api::payments_getOnrampProviders& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IOnrampProviderInfo>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IOnrampProviderInfo>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::vector<std::string>> getOnrampBaseCurrencies(const ::auragram::api::payments_getOnrampBaseCurrencies& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) throw std::runtime_error("Expected TL Vector");
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) throw std::runtime_error("TL Vector count out of bounds");
        std::vector<std::string> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) out.push_back(r.read_string());
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IOnrampAvailability>> getOnrampAvailability(const ::auragram::api::payments_getOnrampAvailability& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IOnrampAvailability>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IOnrampLimits>> getOnrampLimits(const ::auragram::api::payments_getOnrampLimits& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IOnrampLimits>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IOnrampQuote>> getOnrampQuote(const ::auragram::api::payments_getOnrampQuote& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IOnrampQuote>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IOnrampSession>> createOnrampSession(const ::auragram::api::payments_createOnrampSession& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IOnrampSession>(req);
    }
    ::boost::asio::awaitable<bool> withdrawStarGift(const ::auragram::api::payments_withdrawStarGift& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftDepositPayload>> depositStarGift(const ::auragram::api::payments_depositStarGift& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftDepositPayload>(req);
    }
    ::boost::asio::awaitable<bool> displayStarGift(const ::auragram::api::payments_displayStarGift& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> deleteStarGift(const ::auragram::api::payments_deleteStarGift& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> withdrawStarsRevenueToWallet(const ::auragram::api::payments_withdrawStarsRevenueToWallet& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftOnchainSalePayload>> buyStarGiftOnchain(const ::auragram::api::payments_buyStarGiftOnchain& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftOnchainSalePayload>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftOnchainSalePayload>> updateStarGiftOnchainPrice(const ::auragram::api::payments_updateStarGiftOnchainPrice& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftOnchainSalePayload>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftOnchainSalePayload>> cancelStarGiftOnchainSale(const ::auragram::api::payments_cancelStarGiftOnchainSale& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftOnchainSalePayload>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftOnchainOfferTx>> sendStarGiftOnchainOffer(const ::auragram::api::payments_sendStarGiftOnchainOffer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftOnchainOfferTx>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftOnchainOfferTx>> acceptStarGiftOnchainOffer(const ::auragram::api::payments_acceptStarGiftOnchainOffer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftOnchainOfferTx>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> declineStarGiftOnchainOffer(const ::auragram::api::payments_declineStarGiftOnchainOffer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_StarGiftOnchainOfferTx>> cancelStarGiftOnchainOffer(const ::auragram::api::payments_cancelStarGiftOnchainOffer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_StarGiftOnchainOfferTx>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipayments_ResaleStarGifts>> getResaleStarGiftsMerged(const ::auragram::api::payments_getResaleStarGiftsMerged& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipayments_ResaleStarGifts>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class phone_api {
public:
    explicit phone_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IDataJSON>> getCallConfig(const ::auragram::api::phone_getCallConfig& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IDataJSON>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphone_PhoneCall>> requestCall(const ::auragram::api::phone_requestCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphone_PhoneCall>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphone_PhoneCall>> acceptCall(const ::auragram::api::phone_acceptCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphone_PhoneCall>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphone_PhoneCall>> confirmCall(const ::auragram::api::phone_confirmCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphone_PhoneCall>(req);
    }
    ::boost::asio::awaitable<bool> receivedCall(const ::auragram::api::phone_receivedCall& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> discardCall(const ::auragram::api::phone_discardCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> setCallRating(const ::auragram::api::phone_setCallRating& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> saveCallDebug(const ::auragram::api::phone_saveCallDebug& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> sendSignalingData(const ::auragram::api::phone_sendSignalingData& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> createGroupCall(const ::auragram::api::phone_createGroupCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> joinGroupCall(const ::auragram::api::phone_joinGroupCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> leaveGroupCall(const ::auragram::api::phone_leaveGroupCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> inviteToGroupCall(const ::auragram::api::phone_inviteToGroupCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> discardGroupCall(const ::auragram::api::phone_discardGroupCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleGroupCallSettings(const ::auragram::api::phone_toggleGroupCallSettings& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphone_GroupCall>> getGroupCall(const ::auragram::api::phone_getGroupCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphone_GroupCall>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphone_GroupParticipants>> getGroupParticipants(const ::auragram::api::phone_getGroupParticipants& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphone_GroupParticipants>(req);
    }
    ::boost::asio::awaitable<std::vector<int32_t>> checkGroupCall(const ::auragram::api::phone_checkGroupCall& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) throw std::runtime_error("Expected TL Vector");
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) throw std::runtime_error("TL Vector count out of bounds");
        std::vector<int32_t> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) out.push_back(r.read_int32());
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleGroupCallRecord(const ::auragram::api::phone_toggleGroupCallRecord& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editGroupCallParticipant(const ::auragram::api::phone_editGroupCallParticipant& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editGroupCallTitle(const ::auragram::api::phone_editGroupCallTitle& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphone_JoinAsPeers>> getGroupCallJoinAs(const ::auragram::api::phone_getGroupCallJoinAs& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphone_JoinAsPeers>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphone_ExportedGroupCallInvite>> exportGroupCallInvite(const ::auragram::api::phone_exportGroupCallInvite& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphone_ExportedGroupCallInvite>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> toggleGroupCallStartSubscription(const ::auragram::api::phone_toggleGroupCallStartSubscription& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> startScheduledGroupCall(const ::auragram::api::phone_startScheduledGroupCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> saveDefaultGroupCallJoinAs(const ::auragram::api::phone_saveDefaultGroupCallJoinAs& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> joinGroupCallPresentation(const ::auragram::api::phone_joinGroupCallPresentation& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> leaveGroupCallPresentation(const ::auragram::api::phone_leaveGroupCallPresentation& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphone_GroupCallStreamChannels>> getGroupCallStreamChannels(const ::auragram::api::phone_getGroupCallStreamChannels& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphone_GroupCallStreamChannels>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphone_GroupCallStreamRtmpUrl>> getGroupCallStreamRtmpUrl(const ::auragram::api::phone_getGroupCallStreamRtmpUrl& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphone_GroupCallStreamRtmpUrl>(req);
    }
    ::boost::asio::awaitable<bool> saveCallLog(const ::auragram::api::phone_saveCallLog& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> createConferenceCall(const ::auragram::api::phone_createConferenceCall& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deleteConferenceCallParticipants(const ::auragram::api::phone_deleteConferenceCallParticipants& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendConferenceCallBroadcast(const ::auragram::api::phone_sendConferenceCallBroadcast& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> inviteConferenceCallParticipant(const ::auragram::api::phone_inviteConferenceCallParticipant& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> declineConferenceCallInvite(const ::auragram::api::phone_declineConferenceCallInvite& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getGroupCallChainBlocks(const ::auragram::api::phone_getGroupCallChainBlocks& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendGroupCallMessage(const ::auragram::api::phone_sendGroupCallMessage& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<bool> sendGroupCallEncryptedMessage(const ::auragram::api::phone_sendGroupCallEncryptedMessage& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deleteGroupCallMessages(const ::auragram::api::phone_deleteGroupCallMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> deleteGroupCallParticipantMessages(const ::auragram::api::phone_deleteGroupCallParticipantMessages& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphone_GroupCallStars>> getGroupCallStars(const ::auragram::api::phone_getGroupCallStars& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphone_GroupCallStars>(req);
    }
    ::boost::asio::awaitable<bool> saveDefaultSendAs(const ::auragram::api::phone_saveDefaultSendAs& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
private:
    ::auragram::TelegramClient& client_;
};

class photos_api {
public:
    explicit photos_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphotos_Photo>> updateProfilePhoto(const ::auragram::api::photos_updateProfilePhoto& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphotos_Photo>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphotos_Photo>> uploadProfilePhoto(const ::auragram::api::photos_uploadProfilePhoto& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphotos_Photo>(req);
    }
    ::boost::asio::awaitable<std::vector<int64_t>> deletePhotos(const ::auragram::api::photos_deletePhotos& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) throw std::runtime_error("Expected TL Vector");
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) throw std::runtime_error("TL Vector count out of bounds");
        std::vector<int64_t> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) out.push_back(r.read_int64());
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphotos_Photos>> getUserPhotos(const ::auragram::api::photos_getUserPhotos& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphotos_Photos>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iphotos_Photo>> uploadContactProfilePhoto(const ::auragram::api::photos_uploadContactProfilePhoto& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iphotos_Photo>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class premium_api {
public:
    explicit premium_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipremium_BoostsList>> getBoostsList(const ::auragram::api::premium_getBoostsList& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipremium_BoostsList>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipremium_MyBoosts>> getMyBoosts(const ::auragram::api::premium_getMyBoosts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipremium_MyBoosts>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipremium_MyBoosts>> applyBoost(const ::auragram::api::premium_applyBoost& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipremium_MyBoosts>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipremium_BoostsStatus>> getBoostsStatus(const ::auragram::api::premium_getBoostsStatus& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipremium_BoostsStatus>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ipremium_BoostsList>> getUserBoosts(const ::auragram::api::premium_getUserBoosts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ipremium_BoostsList>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class smsjobs_api {
public:
    explicit smsjobs_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ismsjobs_EligibilityToJoin>> isEligibleToJoin(const ::auragram::api::smsjobs_isEligibleToJoin& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ismsjobs_EligibilityToJoin>(req);
    }
    ::boost::asio::awaitable<bool> join(const ::auragram::api::smsjobs_join& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> leave(const ::auragram::api::smsjobs_leave& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> updateSettings(const ::auragram::api::smsjobs_updateSettings& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Ismsjobs_Status>> getStatus(const ::auragram::api::smsjobs_getStatus& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Ismsjobs_Status>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ISmsJob>> getSmsJob(const ::auragram::api::smsjobs_getSmsJob& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ISmsJob>(req);
    }
    ::boost::asio::awaitable<bool> finishJob(const ::auragram::api::smsjobs_finishJob& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
private:
    ::auragram::TelegramClient& client_;
};

class stats_api {
public:
    explicit stats_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istats_BroadcastStats>> getBroadcastStats(const ::auragram::api::stats_getBroadcastStats& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istats_BroadcastStats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IStatsGraph>> loadAsyncGraph(const ::auragram::api::stats_loadAsyncGraph& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IStatsGraph>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istats_MegagroupStats>> getMegagroupStats(const ::auragram::api::stats_getMegagroupStats& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istats_MegagroupStats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istats_PublicForwards>> getMessagePublicForwards(const ::auragram::api::stats_getMessagePublicForwards& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istats_PublicForwards>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istats_MessageStats>> getMessageStats(const ::auragram::api::stats_getMessageStats& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istats_MessageStats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istats_StoryStats>> getStoryStats(const ::auragram::api::stats_getStoryStats& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istats_StoryStats>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istats_PublicForwards>> getStoryPublicForwards(const ::auragram::api::stats_getStoryPublicForwards& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istats_PublicForwards>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istats_PollStats>> getPollStats(const ::auragram::api::stats_getPollStats& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istats_PollStats>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class stickers_api {
public:
    explicit stickers_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_StickerSet>> createStickerSet(const ::auragram::api::stickers_createStickerSet& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_StickerSet>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_StickerSet>> removeStickerFromSet(const ::auragram::api::stickers_removeStickerFromSet& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_StickerSet>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_StickerSet>> changeStickerPosition(const ::auragram::api::stickers_changeStickerPosition& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_StickerSet>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_StickerSet>> addStickerToSet(const ::auragram::api::stickers_addStickerToSet& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_StickerSet>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_StickerSet>> setStickerSetThumb(const ::auragram::api::stickers_setStickerSetThumb& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_StickerSet>(req);
    }
    ::boost::asio::awaitable<bool> checkShortName(const ::auragram::api::stickers_checkShortName& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istickers_SuggestedShortName>> suggestShortName(const ::auragram::api::stickers_suggestShortName& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istickers_SuggestedShortName>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_StickerSet>> changeSticker(const ::auragram::api::stickers_changeSticker& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_StickerSet>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_StickerSet>> renameStickerSet(const ::auragram::api::stickers_renameStickerSet& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_StickerSet>(req);
    }
    ::boost::asio::awaitable<bool> deleteStickerSet(const ::auragram::api::stickers_deleteStickerSet& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_StickerSet>> replaceSticker(const ::auragram::api::stickers_replaceSticker& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_StickerSet>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class stories_api {
public:
    explicit stories_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_CanSendStoryCount>> canSendStory(const ::auragram::api::stories_canSendStory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_CanSendStoryCount>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendStory(const ::auragram::api::stories_sendStory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> editStory(const ::auragram::api::stories_editStory& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::vector<int32_t>> deleteStories(const ::auragram::api::stories_deleteStories& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) throw std::runtime_error("Expected TL Vector");
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) throw std::runtime_error("TL Vector count out of bounds");
        std::vector<int32_t> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) out.push_back(r.read_int32());
        co_return out;
    }
    ::boost::asio::awaitable<std::vector<int32_t>> togglePinned(const ::auragram::api::stories_togglePinned& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) throw std::runtime_error("Expected TL Vector");
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) throw std::runtime_error("TL Vector count out of bounds");
        std::vector<int32_t> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) out.push_back(r.read_int32());
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_AllStories>> getAllStories(const ::auragram::api::stories_getAllStories& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_AllStories>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_Stories>> getPinnedStories(const ::auragram::api::stories_getPinnedStories& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_Stories>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_Stories>> getStoriesArchive(const ::auragram::api::stories_getStoriesArchive& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_Stories>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_Stories>> getStoriesByID(const ::auragram::api::stories_getStoriesByID& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_Stories>(req);
    }
    ::boost::asio::awaitable<bool> toggleAllStoriesHidden(const ::auragram::api::stories_toggleAllStoriesHidden& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<int32_t>> readStories(const ::auragram::api::stories_readStories& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) throw std::runtime_error("Expected TL Vector");
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) throw std::runtime_error("TL Vector count out of bounds");
        std::vector<int32_t> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) out.push_back(r.read_int32());
        co_return out;
    }
    ::boost::asio::awaitable<bool> incrementStoryViews(const ::auragram::api::stories_incrementStoryViews& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_StoryViewsList>> getStoryViewsList(const ::auragram::api::stories_getStoryViewsList& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_StoryViewsList>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_StoryViews>> getStoriesViews(const ::auragram::api::stories_getStoriesViews& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_StoryViews>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IExportedStoryLink>> exportStoryLink(const ::auragram::api::stories_exportStoryLink& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IExportedStoryLink>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IReportResult>> report(const ::auragram::api::stories_report& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IReportResult>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> activateStealthMode(const ::auragram::api::stories_activateStealthMode& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendReaction(const ::auragram::api::stories_sendReaction& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_PeerStories>> getPeerStories(const ::auragram::api::stories_getPeerStories& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_PeerStories>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getAllReadPeerStories(const ::auragram::api::stories_getAllReadPeerStories& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IRecentStory>>> getPeerMaxIDs(const ::auragram::api::stories_getPeerMaxIDs& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IRecentStory>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IRecentStory>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Imessages_Chats>> getChatsToSend(const ::auragram::api::stories_getChatsToSend& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Imessages_Chats>(req);
    }
    ::boost::asio::awaitable<bool> togglePeerStoriesHidden(const ::auragram::api::stories_togglePeerStoriesHidden& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_StoryReactionsList>> getStoryReactionsList(const ::auragram::api::stories_getStoryReactionsList& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_StoryReactionsList>(req);
    }
    ::boost::asio::awaitable<bool> togglePinnedToTop(const ::auragram::api::stories_togglePinnedToTop& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_FoundStories>> searchPosts(const ::auragram::api::stories_searchPosts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_FoundStories>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IStoryAlbum>> createAlbum(const ::auragram::api::stories_createAlbum& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IStoryAlbum>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IStoryAlbum>> updateAlbum(const ::auragram::api::stories_updateAlbum& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IStoryAlbum>(req);
    }
    ::boost::asio::awaitable<bool> reorderAlbums(const ::auragram::api::stories_reorderAlbums& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> deleteAlbum(const ::auragram::api::stories_deleteAlbum& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_Albums>> getAlbums(const ::auragram::api::stories_getAlbums& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_Albums>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Istories_Stories>> getAlbumStories(const ::auragram::api::stories_getAlbumStories& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Istories_Stories>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> startLive(const ::auragram::api::stories_startLive& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class toncenter_api {
public:
    explicit toncenter_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Itoncenter_ApiResponse>> performApiRequest(const ::auragram::api::toncenter_performApiRequest& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Itoncenter_ApiResponse>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Itoncenter_StreamingUrl>> getStreamingUrl(const ::auragram::api::toncenter_getStreamingUrl& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Itoncenter_StreamingUrl>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class updates_api {
public:
    explicit updates_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iupdates_State>> getState(const ::auragram::api::updates_getState& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iupdates_State>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iupdates_Difference>> getDifference(const ::auragram::api::updates_getDifference& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iupdates_Difference>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iupdates_ChannelDifference>> getChannelDifference(const ::auragram::api::updates_getChannelDifference& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iupdates_ChannelDifference>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class upload_api {
public:
    explicit upload_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<bool> saveFilePart(const ::auragram::api::upload_saveFilePart& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iupload_File>> getFile(const ::auragram::api::upload_getFile& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iupload_File>(req);
    }
    ::boost::asio::awaitable<bool> saveBigFilePart(const ::auragram::api::upload_saveBigFilePart& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iupload_WebFile>> getWebFile(const ::auragram::api::upload_getWebFile& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iupload_WebFile>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iupload_CdnFile>> getCdnFile(const ::auragram::api::upload_getCdnFile& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iupload_CdnFile>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IFileHash>>> reuploadCdnFile(const ::auragram::api::upload_reuploadCdnFile& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IFileHash>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IFileHash>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IFileHash>>> getCdnFileHashes(const ::auragram::api::upload_getCdnFileHashes& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IFileHash>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IFileHash>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IFileHash>>> getFileHashes(const ::auragram::api::upload_getFileHashes& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IFileHash>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IFileHash>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
private:
    ::auragram::TelegramClient& client_;
};

class users_api {
public:
    explicit users_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IUser>>> getUsers(const ::auragram::api::users_getUsers& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IUser>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IUser>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iusers_UserFull>> getFullUser(const ::auragram::api::users_getFullUser& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iusers_UserFull>(req);
    }
    ::boost::asio::awaitable<bool> setSecureValueErrors(const ::auragram::api::users_setSecureValueErrors& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::IRequirementToContact>>> getRequirementsToContact(const ::auragram::api::users_getRequirementsToContact& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::IRequirementToContact>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::IRequirementToContact>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iusers_SavedMusic>> getSavedMusic(const ::auragram::api::users_getSavedMusic& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iusers_SavedMusic>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iusers_SavedMusic>> getSavedMusicByID(const ::auragram::api::users_getSavedMusicByID& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iusers_SavedMusic>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> suggestBirthday(const ::auragram::api::users_suggestBirthday& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class wallet_api {
public:
    explicit wallet_api(::auragram::TelegramClient& client) : client_(client) {}
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWalletState>> getState(const ::auragram::api::wallet_getState& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWalletState>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_UserAddresses>> getUserAddresses(const ::auragram::api::wallet_getUserAddresses& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_UserAddresses>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_Transactions>> getTransactions(const ::auragram::api::wallet_getTransactions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_Transactions>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_Transactions>> getTransactionsByIDs(const ::auragram::api::wallet_getTransactionsByIDs& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_Transactions>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_Transactions>> getTransactionsByMsgHash(const ::auragram::api::wallet_getTransactionsByMsgHash& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_Transactions>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_SecretPhraseParts>> exportSecretPhrase(const ::auragram::api::wallet_exportSecretPhrase& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_SecretPhraseParts>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_EncryptedSecretPhrasePart>> fetchEncryptedSecretPhrasePart(const ::auragram::api::wallet_fetchEncryptedSecretPhrasePart& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_EncryptedSecretPhrasePart>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWalletState>> replaceWallet(const ::auragram::api::wallet_replaceWallet& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWalletState>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWalletState>> disableBackup(const ::auragram::api::wallet_disableBackup& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWalletState>(req);
    }
    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::Iwallet_HolderDc>>> getBackupHolderDcs(const ::auragram::api::wallet_getBackupHolderDcs& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        if (r.read_uint32() != 0x1cb5c415U) {
            throw std::runtime_error("Expected TL Vector in response");
        }
        const int32_t cnt = r.read_int32();
        if (cnt < 0 || cnt > 100000) {
            throw std::runtime_error("TL Vector count out of bounds");
        }
        std::vector<std::shared_ptr<::auragram::api::Iwallet_HolderDc>> out;
        out.reserve(static_cast<size_t>(cnt));
        for (int32_t i = 0; i < cnt; ++i) {
            auto obj = ::auragram::api::ITLObject::deserialize(r);
            client_.cache_entities_from_object(obj);
            auto typed = std::dynamic_pointer_cast<::auragram::api::Iwallet_HolderDc>(obj);
            if (!typed) throw std::runtime_error("TL Vector element type mismatch");
            out.push_back(std::move(typed));
        }
        co_return out;
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IWalletState>> enableBackup(const ::auragram::api::wallet_enableBackup& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IWalletState>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_ProofChallenge>> getProofChallenge(const ::auragram::api::wallet_getProofChallenge& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_ProofChallenge>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> sendTransfer(const ::auragram::api::wallet_sendTransfer& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::IUpdates>> getGaslessInfo(const ::auragram::api::wallet_getGaslessInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::IUpdates>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_ExistingBalance>> getExistingWaltBalance(const ::auragram::api::wallet_getExistingWaltBalance& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_ExistingBalance>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_NftItems>> getNfts(const ::auragram::api::wallet_getNfts& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_NftItems>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITonConnectSession>> tonConnectCreateSession(const ::auragram::api::wallet_tonConnectCreateSession& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ITonConnectSession>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_TonConnectChallenge>> tonConnectRegisterKey(const ::auragram::api::wallet_tonConnectRegisterKey& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_TonConnectChallenge>(req);
    }
    ::boost::asio::awaitable<bool> tonConnectSubmitConnectResult(const ::auragram::api::wallet_tonConnectSubmitConnectResult& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_TonConnectPending>> tonConnectGetPending(const ::auragram::api::wallet_tonConnectGetPending& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_TonConnectPending>(req);
    }
    ::boost::asio::awaitable<bool> tonConnectClaimRequest(const ::auragram::api::wallet_tonConnectClaimRequest& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<bool> tonConnectSubmitResponse(const ::auragram::api::wallet_tonConnectSubmitResponse& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITonConnectNextEventId>> tonConnectNextEventId(const ::auragram::api::wallet_tonConnectNextEventId& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::ITonConnectNextEventId>(req);
    }
    ::boost::asio::awaitable<bool> tonConnectCloseSession(const ::auragram::api::wallet_tonConnectCloseSession& req) const {
        ::auragram::mtproto::BinaryWriter w;
        req.serialize(w);
        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));
        ::auragram::mtproto::BinaryReader r(resp);
        co_return r.read_bool();
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_TonConnectSessions>> tonConnectGetSessions(const ::auragram::api::wallet_tonConnectGetSessions& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_TonConnectSessions>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_Card>> setCardStickers(const ::auragram::api::wallet_setCardStickers& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_Card>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_StakingInfo>> getStakingInfo(const ::auragram::api::wallet_getStakingInfo& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_StakingInfo>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_StakingPrepared>> stake(const ::auragram::api::wallet_stake& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_StakingPrepared>(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::Iwallet_StakingPrepared>> unstake(const ::auragram::api::wallet_unstake& req) const {
        co_return co_await client_.invoke_tl<::auragram::api::Iwallet_StakingPrepared>(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

class ClientApi {
public:
    explicit ClientApi(::auragram::TelegramClient& client) : client_(client) {}
    account_api account() const { return account_api(client_); }
    aicompose_api aicompose() const { return aicompose_api(client_); }
    auth_api auth() const { return auth_api(client_); }
    bots_api bots() const { return bots_api(client_); }
    channels_api channels() const { return channels_api(client_); }
    chatlists_api chatlists() const { return chatlists_api(client_); }
    communities_api communities() const { return communities_api(client_); }
    contacts_api contacts() const { return contacts_api(client_); }
    ephemeral_api ephemeral() const { return ephemeral_api(client_); }
    feed_api feed() const { return feed_api(client_); }
    folders_api folders() const { return folders_api(client_); }
    fragment_api fragment() const { return fragment_api(client_); }
    help_api help() const { return help_api(client_); }
    langpack_api langpack() const { return langpack_api(client_); }
    messages_api messages() const { return messages_api(client_); }
    payments_api payments() const { return payments_api(client_); }
    phone_api phone() const { return phone_api(client_); }
    photos_api photos() const { return photos_api(client_); }
    premium_api premium() const { return premium_api(client_); }
    smsjobs_api smsjobs() const { return smsjobs_api(client_); }
    stats_api stats() const { return stats_api(client_); }
    stickers_api stickers() const { return stickers_api(client_); }
    stories_api stories() const { return stories_api(client_); }
    toncenter_api toncenter() const { return toncenter_api(client_); }
    updates_api updates() const { return updates_api(client_); }
    upload_api upload() const { return upload_api(client_); }
    users_api users() const { return users_api(client_); }
    wallet_api wallet() const { return wallet_api(client_); }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> invokeAfterMsg(const ::auragram::api::invokeAfterMsg& req) const {
        co_return co_await client_.invoke_generic(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> invokeAfterMsgs(const ::auragram::api::invokeAfterMsgs& req) const {
        co_return co_await client_.invoke_generic(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> initConnection(const ::auragram::api::initConnection& req) const {
        co_return co_await client_.invoke_generic(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> invokeWithLayer(const ::auragram::api::invokeWithLayer& req) const {
        co_return co_await client_.invoke_generic(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> invokeWithoutUpdates(const ::auragram::api::invokeWithoutUpdates& req) const {
        co_return co_await client_.invoke_generic(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> invokeWithMessagesRange(const ::auragram::api::invokeWithMessagesRange& req) const {
        co_return co_await client_.invoke_generic(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> invokeWithTakeout(const ::auragram::api::invokeWithTakeout& req) const {
        co_return co_await client_.invoke_generic(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> invokeWithBusinessConnection(const ::auragram::api::invokeWithBusinessConnection& req) const {
        co_return co_await client_.invoke_generic(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> invokeWithGooglePlayIntegrity(const ::auragram::api::invokeWithGooglePlayIntegrity& req) const {
        co_return co_await client_.invoke_generic(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> invokeWithApnsSecret(const ::auragram::api::invokeWithApnsSecret& req) const {
        co_return co_await client_.invoke_generic(req);
    }
    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> invokeWithReCaptcha(const ::auragram::api::invokeWithReCaptcha& req) const {
        co_return co_await client_.invoke_generic(req);
    }
private:
    ::auragram::TelegramClient& client_;
};

} // namespace auragram::api
