#include "auragram/mtproto/mtproto_types.hpp"

#include <sstream>
#include <stdexcept>

namespace auragram::mtproto::tl {

void long_::serialize(mtproto::BinaryWriter& _ag_writer) const {
    serialize_body(_ag_writer);
}

void long_::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    (void)_ag_writer;
}

void long_::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    (void)_ag_reader;
}

std::shared_ptr<::auragram::mtproto::tl::long_> long_::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected long_ constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::long_>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void dummyHttpWait::serialize(mtproto::BinaryWriter& _ag_writer) const {
    serialize_body(_ag_writer);
}

void dummyHttpWait::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    (void)_ag_writer;
}

void dummyHttpWait::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    (void)_ag_reader;
}

std::shared_ptr<::auragram::mtproto::tl::dummyHttpWait> dummyHttpWait::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected dummyHttpWait constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::dummyHttpWait>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void resPQ::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void resPQ::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_fixed(this->nonce);
    _ag_writer.write_fixed(this->server_nonce);
    _ag_writer.write_string(this->pq);
    _ag_writer.write_uint32(0x1cb5c415U);
    _ag_writer.write_int32(static_cast<int32_t>((this->server_public_key_fingerprints).size()));
    for (const auto& _ag_item_0 : this->server_public_key_fingerprints) {
        _ag_writer.write_int64(_ag_item_0);
    }
}

void resPQ::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->nonce = _ag_reader.read_fixed<16>();
    this->server_nonce = _ag_reader.read_fixed<16>();
    this->pq = _ag_reader.read_string();
    {
        const uint32_t _ag_magic_0 = _ag_reader.read_uint32();
        if (_ag_magic_0 != 0x1cb5c415U) throw std::runtime_error("Expected boxed Vector constructor 0x1cb5c415");
        const int32_t _ag_count_0 = _ag_reader.read_int32();
        if (_ag_count_0 < 0 || _ag_count_0 > 1000000) throw std::runtime_error("TL vector count out of bounds");
        std::vector<int64_t> _ag_tmp_0;
        _ag_tmp_0.reserve(static_cast<size_t>(_ag_count_0));
        for (int32_t _ag_idx_0 = 0; _ag_idx_0 < _ag_count_0; ++_ag_idx_0) {
            _ag_tmp_0.push_back(_ag_reader.read_int64());
        }
        this->server_public_key_fingerprints = std::move(_ag_tmp_0);
    }
}

std::shared_ptr<::auragram::mtproto::tl::resPQ> resPQ::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected resPQ constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::resPQ>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void p_q_inner_data_dc::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void p_q_inner_data_dc::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_string(this->pq);
    _ag_writer.write_string(this->p);
    _ag_writer.write_string(this->q);
    _ag_writer.write_fixed(this->nonce);
    _ag_writer.write_fixed(this->server_nonce);
    _ag_writer.write_fixed(this->new_nonce);
    _ag_writer.write_int32(this->dc);
}

void p_q_inner_data_dc::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->pq = _ag_reader.read_string();
    this->p = _ag_reader.read_string();
    this->q = _ag_reader.read_string();
    this->nonce = _ag_reader.read_fixed<16>();
    this->server_nonce = _ag_reader.read_fixed<16>();
    this->new_nonce = _ag_reader.read_fixed<32>();
    this->dc = _ag_reader.read_int32();
}

std::shared_ptr<::auragram::mtproto::tl::p_q_inner_data_dc> p_q_inner_data_dc::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected p_q_inner_data_dc constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::p_q_inner_data_dc>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void p_q_inner_data_temp_dc::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void p_q_inner_data_temp_dc::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_string(this->pq);
    _ag_writer.write_string(this->p);
    _ag_writer.write_string(this->q);
    _ag_writer.write_fixed(this->nonce);
    _ag_writer.write_fixed(this->server_nonce);
    _ag_writer.write_fixed(this->new_nonce);
    _ag_writer.write_int32(this->dc);
    _ag_writer.write_int32(this->expires_in);
}

void p_q_inner_data_temp_dc::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->pq = _ag_reader.read_string();
    this->p = _ag_reader.read_string();
    this->q = _ag_reader.read_string();
    this->nonce = _ag_reader.read_fixed<16>();
    this->server_nonce = _ag_reader.read_fixed<16>();
    this->new_nonce = _ag_reader.read_fixed<32>();
    this->dc = _ag_reader.read_int32();
    this->expires_in = _ag_reader.read_int32();
}

std::shared_ptr<::auragram::mtproto::tl::p_q_inner_data_temp_dc> p_q_inner_data_temp_dc::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected p_q_inner_data_temp_dc constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::p_q_inner_data_temp_dc>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void server_DH_params_ok::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void server_DH_params_ok::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_fixed(this->nonce);
    _ag_writer.write_fixed(this->server_nonce);
    _ag_writer.write_string(this->encrypted_answer);
}

void server_DH_params_ok::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->nonce = _ag_reader.read_fixed<16>();
    this->server_nonce = _ag_reader.read_fixed<16>();
    this->encrypted_answer = _ag_reader.read_string();
}

std::shared_ptr<::auragram::mtproto::tl::server_DH_params_ok> server_DH_params_ok::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected server_DH_params_ok constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::server_DH_params_ok>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void server_DH_inner_data::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void server_DH_inner_data::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_fixed(this->nonce);
    _ag_writer.write_fixed(this->server_nonce);
    _ag_writer.write_int32(this->g);
    _ag_writer.write_string(this->dh_prime);
    _ag_writer.write_string(this->g_a);
    _ag_writer.write_int32(this->server_time);
}

void server_DH_inner_data::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->nonce = _ag_reader.read_fixed<16>();
    this->server_nonce = _ag_reader.read_fixed<16>();
    this->g = _ag_reader.read_int32();
    this->dh_prime = _ag_reader.read_string();
    this->g_a = _ag_reader.read_string();
    this->server_time = _ag_reader.read_int32();
}

std::shared_ptr<::auragram::mtproto::tl::server_DH_inner_data> server_DH_inner_data::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected server_DH_inner_data constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::server_DH_inner_data>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void client_DH_inner_data::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void client_DH_inner_data::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_fixed(this->nonce);
    _ag_writer.write_fixed(this->server_nonce);
    _ag_writer.write_int64(this->retry_id);
    _ag_writer.write_string(this->g_b);
}

void client_DH_inner_data::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->nonce = _ag_reader.read_fixed<16>();
    this->server_nonce = _ag_reader.read_fixed<16>();
    this->retry_id = _ag_reader.read_int64();
    this->g_b = _ag_reader.read_string();
}

std::shared_ptr<::auragram::mtproto::tl::client_DH_inner_data> client_DH_inner_data::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected client_DH_inner_data constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::client_DH_inner_data>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void dh_gen_ok::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void dh_gen_ok::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_fixed(this->nonce);
    _ag_writer.write_fixed(this->server_nonce);
    _ag_writer.write_fixed(this->new_nonce_hash1);
}

void dh_gen_ok::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->nonce = _ag_reader.read_fixed<16>();
    this->server_nonce = _ag_reader.read_fixed<16>();
    this->new_nonce_hash1 = _ag_reader.read_fixed<16>();
}

std::shared_ptr<::auragram::mtproto::tl::dh_gen_ok> dh_gen_ok::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected dh_gen_ok constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::dh_gen_ok>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void dh_gen_retry::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void dh_gen_retry::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_fixed(this->nonce);
    _ag_writer.write_fixed(this->server_nonce);
    _ag_writer.write_fixed(this->new_nonce_hash2);
}

void dh_gen_retry::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->nonce = _ag_reader.read_fixed<16>();
    this->server_nonce = _ag_reader.read_fixed<16>();
    this->new_nonce_hash2 = _ag_reader.read_fixed<16>();
}

std::shared_ptr<::auragram::mtproto::tl::dh_gen_retry> dh_gen_retry::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected dh_gen_retry constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::dh_gen_retry>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void dh_gen_fail::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void dh_gen_fail::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_fixed(this->nonce);
    _ag_writer.write_fixed(this->server_nonce);
    _ag_writer.write_fixed(this->new_nonce_hash3);
}

void dh_gen_fail::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->nonce = _ag_reader.read_fixed<16>();
    this->server_nonce = _ag_reader.read_fixed<16>();
    this->new_nonce_hash3 = _ag_reader.read_fixed<16>();
}

std::shared_ptr<::auragram::mtproto::tl::dh_gen_fail> dh_gen_fail::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected dh_gen_fail constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::dh_gen_fail>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void bind_auth_key_inner::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void bind_auth_key_inner::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->nonce);
    _ag_writer.write_int64(this->temp_auth_key_id);
    _ag_writer.write_int64(this->perm_auth_key_id);
    _ag_writer.write_int64(this->temp_session_id);
    _ag_writer.write_int32(this->expires_at);
}

void bind_auth_key_inner::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->nonce = _ag_reader.read_int64();
    this->temp_auth_key_id = _ag_reader.read_int64();
    this->perm_auth_key_id = _ag_reader.read_int64();
    this->temp_session_id = _ag_reader.read_int64();
    this->expires_at = _ag_reader.read_int32();
}

std::shared_ptr<::auragram::mtproto::tl::bind_auth_key_inner> bind_auth_key_inner::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected bind_auth_key_inner constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::bind_auth_key_inner>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void rpc_error::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void rpc_error::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int32(this->error_code);
    _ag_writer.write_string(this->error_message);
}

void rpc_error::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->error_code = _ag_reader.read_int32();
    this->error_message = _ag_reader.read_string();
}

std::shared_ptr<::auragram::mtproto::tl::rpc_error> rpc_error::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected rpc_error constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::rpc_error>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void rpc_answer_unknown::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void rpc_answer_unknown::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    (void)_ag_writer;
}

void rpc_answer_unknown::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    (void)_ag_reader;
}

std::shared_ptr<::auragram::mtproto::tl::rpc_answer_unknown> rpc_answer_unknown::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected rpc_answer_unknown constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::rpc_answer_unknown>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void rpc_answer_dropped_running::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void rpc_answer_dropped_running::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    (void)_ag_writer;
}

void rpc_answer_dropped_running::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    (void)_ag_reader;
}

std::shared_ptr<::auragram::mtproto::tl::rpc_answer_dropped_running> rpc_answer_dropped_running::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected rpc_answer_dropped_running constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::rpc_answer_dropped_running>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void rpc_answer_dropped::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void rpc_answer_dropped::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->msg_id);
    _ag_writer.write_int32(this->seq_no);
    _ag_writer.write_int32(this->bytes);
}

void rpc_answer_dropped::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->msg_id = _ag_reader.read_int64();
    this->seq_no = _ag_reader.read_int32();
    this->bytes = _ag_reader.read_int32();
}

std::shared_ptr<::auragram::mtproto::tl::rpc_answer_dropped> rpc_answer_dropped::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected rpc_answer_dropped constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::rpc_answer_dropped>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void future_salt::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void future_salt::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int32(this->valid_since);
    _ag_writer.write_int32(this->valid_until);
    _ag_writer.write_int64(this->salt);
}

void future_salt::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->valid_since = _ag_reader.read_int32();
    this->valid_until = _ag_reader.read_int32();
    this->salt = _ag_reader.read_int64();
}

std::shared_ptr<::auragram::mtproto::tl::future_salt> future_salt::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected future_salt constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::future_salt>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void future_salts::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void future_salts::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->req_msg_id);
    _ag_writer.write_int32(this->now);
    _ag_writer.write_int32(static_cast<int32_t>((this->salts).size()));
    for (const auto& _ag_item_0 : this->salts) {
        (_ag_item_0).serialize_body(_ag_writer);
    }
}

void future_salts::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->req_msg_id = _ag_reader.read_int64();
    this->now = _ag_reader.read_int32();
    {
        const int32_t _ag_count_0 = _ag_reader.read_int32();
        if (_ag_count_0 < 0 || _ag_count_0 > 1000000) throw std::runtime_error("TL vector count out of bounds");
        std::vector<future_salt> _ag_tmp_0;
        _ag_tmp_0.reserve(static_cast<size_t>(_ag_count_0));
        for (int32_t _ag_idx_0 = 0; _ag_idx_0 < _ag_count_0; ++_ag_idx_0) {
            future_salt _ag_elem_0;
            _ag_elem_0.deserialize_body(_ag_reader);
            _ag_tmp_0.push_back(std::move(_ag_elem_0));
        }
        this->salts = std::move(_ag_tmp_0);
    }
}

std::shared_ptr<::auragram::mtproto::tl::future_salts> future_salts::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected future_salts constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::future_salts>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void pong::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void pong::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->msg_id);
    _ag_writer.write_int64(this->ping_id);
}

void pong::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->msg_id = _ag_reader.read_int64();
    this->ping_id = _ag_reader.read_int64();
}

std::shared_ptr<::auragram::mtproto::tl::pong> pong::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected pong constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::pong>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void new_session_created::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void new_session_created::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->first_msg_id);
    _ag_writer.write_int64(this->unique_id);
    _ag_writer.write_int64(this->server_salt);
}

void new_session_created::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->first_msg_id = _ag_reader.read_int64();
    this->unique_id = _ag_reader.read_int64();
    this->server_salt = _ag_reader.read_int64();
}

std::shared_ptr<::auragram::mtproto::tl::new_session_created> new_session_created::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected new_session_created constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::new_session_created>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void gzip_packed::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void gzip_packed::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_string(this->packed_data);
}

void gzip_packed::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->packed_data = _ag_reader.read_string();
}

std::shared_ptr<::auragram::mtproto::tl::gzip_packed> gzip_packed::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected gzip_packed constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::gzip_packed>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void msgs_ack::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void msgs_ack::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(0x1cb5c415U);
    _ag_writer.write_int32(static_cast<int32_t>((this->msg_ids).size()));
    for (const auto& _ag_item_0 : this->msg_ids) {
        _ag_writer.write_int64(_ag_item_0);
    }
}

void msgs_ack::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    {
        const uint32_t _ag_magic_0 = _ag_reader.read_uint32();
        if (_ag_magic_0 != 0x1cb5c415U) throw std::runtime_error("Expected boxed Vector constructor 0x1cb5c415");
        const int32_t _ag_count_0 = _ag_reader.read_int32();
        if (_ag_count_0 < 0 || _ag_count_0 > 1000000) throw std::runtime_error("TL vector count out of bounds");
        std::vector<int64_t> _ag_tmp_0;
        _ag_tmp_0.reserve(static_cast<size_t>(_ag_count_0));
        for (int32_t _ag_idx_0 = 0; _ag_idx_0 < _ag_count_0; ++_ag_idx_0) {
            _ag_tmp_0.push_back(_ag_reader.read_int64());
        }
        this->msg_ids = std::move(_ag_tmp_0);
    }
}

std::shared_ptr<::auragram::mtproto::tl::msgs_ack> msgs_ack::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected msgs_ack constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::msgs_ack>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void bad_msg_notification::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void bad_msg_notification::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->bad_msg_id);
    _ag_writer.write_int32(this->bad_msg_seqno);
    _ag_writer.write_int32(this->error_code);
}

void bad_msg_notification::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->bad_msg_id = _ag_reader.read_int64();
    this->bad_msg_seqno = _ag_reader.read_int32();
    this->error_code = _ag_reader.read_int32();
}

std::shared_ptr<::auragram::mtproto::tl::bad_msg_notification> bad_msg_notification::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected bad_msg_notification constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::bad_msg_notification>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void bad_server_salt::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void bad_server_salt::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->bad_msg_id);
    _ag_writer.write_int32(this->bad_msg_seqno);
    _ag_writer.write_int32(this->error_code);
    _ag_writer.write_int64(this->new_server_salt);
}

void bad_server_salt::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->bad_msg_id = _ag_reader.read_int64();
    this->bad_msg_seqno = _ag_reader.read_int32();
    this->error_code = _ag_reader.read_int32();
    this->new_server_salt = _ag_reader.read_int64();
}

std::shared_ptr<::auragram::mtproto::tl::bad_server_salt> bad_server_salt::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected bad_server_salt constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::bad_server_salt>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void msg_resend_req::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void msg_resend_req::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(0x1cb5c415U);
    _ag_writer.write_int32(static_cast<int32_t>((this->msg_ids).size()));
    for (const auto& _ag_item_0 : this->msg_ids) {
        _ag_writer.write_int64(_ag_item_0);
    }
}

void msg_resend_req::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    {
        const uint32_t _ag_magic_0 = _ag_reader.read_uint32();
        if (_ag_magic_0 != 0x1cb5c415U) throw std::runtime_error("Expected boxed Vector constructor 0x1cb5c415");
        const int32_t _ag_count_0 = _ag_reader.read_int32();
        if (_ag_count_0 < 0 || _ag_count_0 > 1000000) throw std::runtime_error("TL vector count out of bounds");
        std::vector<int64_t> _ag_tmp_0;
        _ag_tmp_0.reserve(static_cast<size_t>(_ag_count_0));
        for (int32_t _ag_idx_0 = 0; _ag_idx_0 < _ag_count_0; ++_ag_idx_0) {
            _ag_tmp_0.push_back(_ag_reader.read_int64());
        }
        this->msg_ids = std::move(_ag_tmp_0);
    }
}

std::shared_ptr<::auragram::mtproto::tl::msg_resend_req> msg_resend_req::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected msg_resend_req constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::msg_resend_req>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void msgs_state_req::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void msgs_state_req::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(0x1cb5c415U);
    _ag_writer.write_int32(static_cast<int32_t>((this->msg_ids).size()));
    for (const auto& _ag_item_0 : this->msg_ids) {
        _ag_writer.write_int64(_ag_item_0);
    }
}

void msgs_state_req::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    {
        const uint32_t _ag_magic_0 = _ag_reader.read_uint32();
        if (_ag_magic_0 != 0x1cb5c415U) throw std::runtime_error("Expected boxed Vector constructor 0x1cb5c415");
        const int32_t _ag_count_0 = _ag_reader.read_int32();
        if (_ag_count_0 < 0 || _ag_count_0 > 1000000) throw std::runtime_error("TL vector count out of bounds");
        std::vector<int64_t> _ag_tmp_0;
        _ag_tmp_0.reserve(static_cast<size_t>(_ag_count_0));
        for (int32_t _ag_idx_0 = 0; _ag_idx_0 < _ag_count_0; ++_ag_idx_0) {
            _ag_tmp_0.push_back(_ag_reader.read_int64());
        }
        this->msg_ids = std::move(_ag_tmp_0);
    }
}

std::shared_ptr<::auragram::mtproto::tl::msgs_state_req> msgs_state_req::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected msgs_state_req constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::msgs_state_req>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void msgs_state_info::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void msgs_state_info::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->req_msg_id);
    _ag_writer.write_string(this->info);
}

void msgs_state_info::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->req_msg_id = _ag_reader.read_int64();
    this->info = _ag_reader.read_string();
}

std::shared_ptr<::auragram::mtproto::tl::msgs_state_info> msgs_state_info::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected msgs_state_info constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::msgs_state_info>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void msgs_all_info::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void msgs_all_info::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(0x1cb5c415U);
    _ag_writer.write_int32(static_cast<int32_t>((this->msg_ids).size()));
    for (const auto& _ag_item_0 : this->msg_ids) {
        _ag_writer.write_int64(_ag_item_0);
    }
    _ag_writer.write_string(this->info);
}

void msgs_all_info::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    {
        const uint32_t _ag_magic_0 = _ag_reader.read_uint32();
        if (_ag_magic_0 != 0x1cb5c415U) throw std::runtime_error("Expected boxed Vector constructor 0x1cb5c415");
        const int32_t _ag_count_0 = _ag_reader.read_int32();
        if (_ag_count_0 < 0 || _ag_count_0 > 1000000) throw std::runtime_error("TL vector count out of bounds");
        std::vector<int64_t> _ag_tmp_0;
        _ag_tmp_0.reserve(static_cast<size_t>(_ag_count_0));
        for (int32_t _ag_idx_0 = 0; _ag_idx_0 < _ag_count_0; ++_ag_idx_0) {
            _ag_tmp_0.push_back(_ag_reader.read_int64());
        }
        this->msg_ids = std::move(_ag_tmp_0);
    }
    this->info = _ag_reader.read_string();
}

std::shared_ptr<::auragram::mtproto::tl::msgs_all_info> msgs_all_info::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected msgs_all_info constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::msgs_all_info>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void msg_detailed_info::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void msg_detailed_info::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->msg_id);
    _ag_writer.write_int64(this->answer_msg_id);
    _ag_writer.write_int32(this->bytes);
    _ag_writer.write_int32(this->status);
}

void msg_detailed_info::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->msg_id = _ag_reader.read_int64();
    this->answer_msg_id = _ag_reader.read_int64();
    this->bytes = _ag_reader.read_int32();
    this->status = _ag_reader.read_int32();
}

std::shared_ptr<::auragram::mtproto::tl::msg_detailed_info> msg_detailed_info::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected msg_detailed_info constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::msg_detailed_info>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void msg_new_detailed_info::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void msg_new_detailed_info::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->answer_msg_id);
    _ag_writer.write_int32(this->bytes);
    _ag_writer.write_int32(this->status);
}

void msg_new_detailed_info::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->answer_msg_id = _ag_reader.read_int64();
    this->bytes = _ag_reader.read_int32();
    this->status = _ag_reader.read_int32();
}

std::shared_ptr<::auragram::mtproto::tl::msg_new_detailed_info> msg_new_detailed_info::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected msg_new_detailed_info constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::msg_new_detailed_info>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void rsa_public_key::serialize(mtproto::BinaryWriter& _ag_writer) const {
    serialize_body(_ag_writer);
}

void rsa_public_key::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_string(this->n);
    _ag_writer.write_string(this->e);
}

void rsa_public_key::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->n = _ag_reader.read_string();
    this->e = _ag_reader.read_string();
}

std::shared_ptr<::auragram::mtproto::tl::rsa_public_key> rsa_public_key::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected rsa_public_key constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::rsa_public_key>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void destroy_auth_key_ok::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void destroy_auth_key_ok::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    (void)_ag_writer;
}

void destroy_auth_key_ok::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    (void)_ag_reader;
}

std::shared_ptr<::auragram::mtproto::tl::destroy_auth_key_ok> destroy_auth_key_ok::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected destroy_auth_key_ok constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::destroy_auth_key_ok>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void destroy_auth_key_none::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void destroy_auth_key_none::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    (void)_ag_writer;
}

void destroy_auth_key_none::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    (void)_ag_reader;
}

std::shared_ptr<::auragram::mtproto::tl::destroy_auth_key_none> destroy_auth_key_none::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected destroy_auth_key_none constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::destroy_auth_key_none>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void destroy_auth_key_fail::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void destroy_auth_key_fail::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    (void)_ag_writer;
}

void destroy_auth_key_fail::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    (void)_ag_reader;
}

std::shared_ptr<::auragram::mtproto::tl::destroy_auth_key_fail> destroy_auth_key_fail::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected destroy_auth_key_fail constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::destroy_auth_key_fail>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void req_pq_multi::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void req_pq_multi::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_fixed(this->nonce);
}

void req_pq_multi::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->nonce = _ag_reader.read_fixed<16>();
}

std::shared_ptr<::auragram::mtproto::tl::req_pq_multi> req_pq_multi::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected req_pq_multi constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::req_pq_multi>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void req_DH_params::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void req_DH_params::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_fixed(this->nonce);
    _ag_writer.write_fixed(this->server_nonce);
    _ag_writer.write_string(this->p);
    _ag_writer.write_string(this->q);
    _ag_writer.write_int64(this->public_key_fingerprint);
    _ag_writer.write_string(this->encrypted_data);
}

void req_DH_params::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->nonce = _ag_reader.read_fixed<16>();
    this->server_nonce = _ag_reader.read_fixed<16>();
    this->p = _ag_reader.read_string();
    this->q = _ag_reader.read_string();
    this->public_key_fingerprint = _ag_reader.read_int64();
    this->encrypted_data = _ag_reader.read_string();
}

std::shared_ptr<::auragram::mtproto::tl::req_DH_params> req_DH_params::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected req_DH_params constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::req_DH_params>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void set_client_DH_params::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void set_client_DH_params::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_fixed(this->nonce);
    _ag_writer.write_fixed(this->server_nonce);
    _ag_writer.write_string(this->encrypted_data);
}

void set_client_DH_params::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->nonce = _ag_reader.read_fixed<16>();
    this->server_nonce = _ag_reader.read_fixed<16>();
    this->encrypted_data = _ag_reader.read_string();
}

std::shared_ptr<::auragram::mtproto::tl::set_client_DH_params> set_client_DH_params::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected set_client_DH_params constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::set_client_DH_params>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void rpc_drop_answer::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void rpc_drop_answer::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->req_msg_id);
}

void rpc_drop_answer::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->req_msg_id = _ag_reader.read_int64();
}

std::shared_ptr<::auragram::mtproto::tl::rpc_drop_answer> rpc_drop_answer::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected rpc_drop_answer constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::rpc_drop_answer>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void get_future_salts::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void get_future_salts::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int32(this->num);
}

void get_future_salts::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->num = _ag_reader.read_int32();
}

std::shared_ptr<::auragram::mtproto::tl::get_future_salts> get_future_salts::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected get_future_salts constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::get_future_salts>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void ping_delay_disconnect::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void ping_delay_disconnect::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int64(this->ping_id);
    _ag_writer.write_int32(this->disconnect_delay);
}

void ping_delay_disconnect::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->ping_id = _ag_reader.read_int64();
    this->disconnect_delay = _ag_reader.read_int32();
}

std::shared_ptr<::auragram::mtproto::tl::ping_delay_disconnect> ping_delay_disconnect::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected ping_delay_disconnect constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::ping_delay_disconnect>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void http_wait::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void http_wait::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_int32(this->max_delay);
    _ag_writer.write_int32(this->wait_after);
    _ag_writer.write_int32(this->max_wait);
}

void http_wait::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    this->max_delay = _ag_reader.read_int32();
    this->wait_after = _ag_reader.read_int32();
    this->max_wait = _ag_reader.read_int32();
}

std::shared_ptr<::auragram::mtproto::tl::http_wait> http_wait::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected http_wait constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::http_wait>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

void destroy_auth_key::serialize(mtproto::BinaryWriter& _ag_writer) const {
    _ag_writer.write_uint32(ID);
    serialize_body(_ag_writer);
}

void destroy_auth_key::serialize_body(mtproto::BinaryWriter& _ag_writer) const {
    (void)_ag_writer;
}

void destroy_auth_key::deserialize_body(mtproto::BinaryReader& _ag_reader) {
    (void)_ag_reader;
}

std::shared_ptr<::auragram::mtproto::tl::destroy_auth_key> destroy_auth_key::deserialize(mtproto::BinaryReader& _ag_reader) {
    const uint32_t _ag_ctor = _ag_reader.read_uint32();
    if (_ag_ctor != ID) {
        std::ostringstream _ag_ss;
        _ag_ss << "Expected destroy_auth_key constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;
        throw std::runtime_error(_ag_ss.str());
    }
    auto _ag_obj = std::make_shared<::auragram::mtproto::tl::destroy_auth_key>();
    _ag_obj->deserialize_body(_ag_reader);
    return _ag_obj;
}

} // namespace auragram::mtproto::tl
