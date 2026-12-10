#include "auragram/mtproto/mtproto_types.hpp"

#include <sstream>
#include <stdexcept>

namespace auragram::mtproto::tl {

std::shared_ptr<IMTProtoObject> create_tl_object(uint32_t constructor_id) {
    switch (constructor_id) {
        case 0x05162463U: return std::make_shared<::auragram::mtproto::tl::resPQ>();
        case 0xa9f55f95U: return std::make_shared<::auragram::mtproto::tl::p_q_inner_data_dc>();
        case 0x56fddf88U: return std::make_shared<::auragram::mtproto::tl::p_q_inner_data_temp_dc>();
        case 0xd0e8075cU: return std::make_shared<::auragram::mtproto::tl::server_DH_params_ok>();
        case 0xb5890dbaU: return std::make_shared<::auragram::mtproto::tl::server_DH_inner_data>();
        case 0x6643b654U: return std::make_shared<::auragram::mtproto::tl::client_DH_inner_data>();
        case 0x3bcbf734U: return std::make_shared<::auragram::mtproto::tl::dh_gen_ok>();
        case 0x46dc1fb9U: return std::make_shared<::auragram::mtproto::tl::dh_gen_retry>();
        case 0xa69dae02U: return std::make_shared<::auragram::mtproto::tl::dh_gen_fail>();
        case 0x75a3f765U: return std::make_shared<::auragram::mtproto::tl::bind_auth_key_inner>();
        case 0x2144ca19U: return std::make_shared<::auragram::mtproto::tl::rpc_error>();
        case 0x5e2ad36eU: return std::make_shared<::auragram::mtproto::tl::rpc_answer_unknown>();
        case 0xcd78e586U: return std::make_shared<::auragram::mtproto::tl::rpc_answer_dropped_running>();
        case 0xa43ad8b7U: return std::make_shared<::auragram::mtproto::tl::rpc_answer_dropped>();
        case 0x0949d9dcU: return std::make_shared<::auragram::mtproto::tl::future_salt>();
        case 0xae500895U: return std::make_shared<::auragram::mtproto::tl::future_salts>();
        case 0x347773c5U: return std::make_shared<::auragram::mtproto::tl::pong>();
        case 0x9ec20908U: return std::make_shared<::auragram::mtproto::tl::new_session_created>();
        case 0x3072cfa1U: return std::make_shared<::auragram::mtproto::tl::gzip_packed>();
        case 0x62d6b459U: return std::make_shared<::auragram::mtproto::tl::msgs_ack>();
        case 0xa7eff811U: return std::make_shared<::auragram::mtproto::tl::bad_msg_notification>();
        case 0xedab447bU: return std::make_shared<::auragram::mtproto::tl::bad_server_salt>();
        case 0x7d861a08U: return std::make_shared<::auragram::mtproto::tl::msg_resend_req>();
        case 0xda69fb52U: return std::make_shared<::auragram::mtproto::tl::msgs_state_req>();
        case 0x04deb57dU: return std::make_shared<::auragram::mtproto::tl::msgs_state_info>();
        case 0x8cc0d131U: return std::make_shared<::auragram::mtproto::tl::msgs_all_info>();
        case 0x276d3ec6U: return std::make_shared<::auragram::mtproto::tl::msg_detailed_info>();
        case 0x809db6dfU: return std::make_shared<::auragram::mtproto::tl::msg_new_detailed_info>();
        case 0xf660e1d4U: return std::make_shared<::auragram::mtproto::tl::destroy_auth_key_ok>();
        case 0x0a9f2259U: return std::make_shared<::auragram::mtproto::tl::destroy_auth_key_none>();
        case 0xea109b13U: return std::make_shared<::auragram::mtproto::tl::destroy_auth_key_fail>();
        case 0xbe7e8ef1U: return std::make_shared<::auragram::mtproto::tl::req_pq_multi>();
        case 0xd712e4beU: return std::make_shared<::auragram::mtproto::tl::req_DH_params>();
        case 0xf5045f1fU: return std::make_shared<::auragram::mtproto::tl::set_client_DH_params>();
        case 0x58e4a740U: return std::make_shared<::auragram::mtproto::tl::rpc_drop_answer>();
        case 0xb921bd04U: return std::make_shared<::auragram::mtproto::tl::get_future_salts>();
        case 0xf3427b8cU: return std::make_shared<::auragram::mtproto::tl::ping_delay_disconnect>();
        case 0x9299359fU: return std::make_shared<::auragram::mtproto::tl::http_wait>();
        case 0xd1435160U: return std::make_shared<::auragram::mtproto::tl::destroy_auth_key>();
        default: return nullptr;
    }
}

std::shared_ptr<IMTProtoObject> IMTProtoObject::deserialize(mtproto::BinaryReader& reader) {
    struct DepthGuard {
        int& depth;
        explicit DepthGuard(int& d) : depth(d) {
            if (++depth > 1024) {
                --depth;
                throw std::runtime_error("TL deserialization exceeded maximum nesting depth");
            }
        }
        ~DepthGuard() { --depth; }
    };
    thread_local int tl_decode_depth = 0;
    DepthGuard guard(tl_decode_depth);
    const uint32_t ctor = reader.read_uint32();
    auto obj = create_tl_object(ctor);
    if (!obj) {
        std::ostringstream ss;
        ss << "Unknown TL constructor ID: 0x" << std::hex << ctor;
        throw std::runtime_error(ss.str());
    }
    obj->deserialize_body(reader);
    return obj;
}

} // namespace auragram::mtproto::tl
