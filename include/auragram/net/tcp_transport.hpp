#pragma once

#include <boost/asio.hpp>
#include <boost/asio/awaitable.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <algorithm>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <openssl/evp.h>
#include <openssl/rand.h>

namespace auragram::net {

using boost::asio::awaitable;
using boost::asio::ip::tcp;
namespace asio = boost::asio;

enum class ProxyType {
    Socks5,
    Http
};

struct ProxyConfig {
    using Type = ProxyType;

    std::string host;
    uint16_t port{0};
    std::string username;
    std::string password;
    std::string user;
    std::string pass;
    ProxyType type{ProxyType::Socks5};

    ProxyConfig() = default;

    ProxyConfig(std::string h, uint16_t p, std::string u = "", std::string pw = "", ProxyType t = ProxyType::Socks5)
        : host(std::move(h)), port(p), username(u), password(pw), user(std::move(u)), pass(std::move(pw)), type(t) {}

    std::string get_user() const {
        return !username.empty() ? username : user;
    }

    std::string get_pass() const {
        return !password.empty() ? password : pass;
    }

    bool has_auth() const {
        return !get_user().empty() || !get_pass().empty();
    }

    static ProxyConfig socks5(std::string h, uint16_t p, std::string u = "", std::string pw = "") {
        return ProxyConfig{std::move(h), p, std::move(u), std::move(pw), ProxyType::Socks5};
    }

    static ProxyConfig http(std::string h, uint16_t p, std::string u = "", std::string pw = "") {
        return ProxyConfig{std::move(h), p, std::move(u), std::move(pw), ProxyType::Http};
    }
};

namespace detail {

inline std::string base64_encode(const std::string& in) {
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0, valb = -6;
    for (uint8_t c : in) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(table[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) out.push_back(table[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}

} // namespace detail

class ProxyTransport {
public:
    explicit ProxyTransport(asio::io_context& io_context)
        : socket_(io_context) {}

    explicit ProxyTransport(asio::io_context& io_context, ProxyConfig config)
        : socket_(io_context), proxy_config_(std::move(config)) {}

    tcp::socket& socket() { return socket_; }
    const tcp::socket& socket() const { return socket_; }
    tcp::socket release_socket() { return std::move(socket_); }

    void set_proxy(ProxyConfig config) { proxy_config_ = std::move(config); }
    const std::optional<ProxyConfig>& proxy() const { return proxy_config_; }

    // Performs SOCKS5 handshake over an already connected socket
    static awaitable<void> perform_socks5_handshake(
        tcp::socket& socket,
        const std::string& target_host,
        uint16_t target_port,
        const ProxyConfig& proxy) 
    {
        // 1. Send SOCKS5 greeting
        std::vector<uint8_t> greeting;
        greeting.push_back(0x05); // SOCKS version 5
        if (proxy.has_auth()) {
            greeting.push_back(0x02); // 2 methods offered
            greeting.push_back(0x00); // NO AUTHENTICATION REQUIRED
            greeting.push_back(0x02); // USERNAME/PASSWORD
        } else {
            greeting.push_back(0x01); // 1 method offered
            greeting.push_back(0x00); // NO AUTHENTICATION REQUIRED
        }

        co_await asio::async_write(socket, asio::buffer(greeting), asio::use_awaitable);

        // 2. Read server's method selection
        uint8_t method_resp[2] = {0, 0};
        co_await asio::async_read(socket, asio::buffer(method_resp, 2), asio::use_awaitable);

        if (method_resp[0] != 0x05) {
            throw std::runtime_error("Invalid SOCKS5 version in server greeting response: " +
                                     std::to_string(static_cast<int>(method_resp[0])));
        }

        if (method_resp[1] == 0xFF) {
            throw std::runtime_error("SOCKS5 proxy rejected authentication methods (0xFF: no acceptable methods)");
        }

        if (method_resp[1] == 0x02) {
            // Username/Password authentication (RFC 1929)
            std::string user = proxy.get_user();
            std::string pass = proxy.get_pass();
            if (user.size() > 255 || pass.size() > 255) {
                throw std::runtime_error("SOCKS5 username or password exceeds maximum length of 255 bytes");
            }

            std::vector<uint8_t> auth_req;
            auth_req.push_back(0x01); // Subnegotiation version 1
            auth_req.push_back(static_cast<uint8_t>(user.size()));
            auth_req.insert(auth_req.end(), user.begin(), user.end());
            auth_req.push_back(static_cast<uint8_t>(pass.size()));
            auth_req.insert(auth_req.end(), pass.begin(), pass.end());

            co_await asio::async_write(socket, asio::buffer(auth_req), asio::use_awaitable);

            uint8_t auth_resp[2] = {0, 0};
            co_await asio::async_read(socket, asio::buffer(auth_resp, 2), asio::use_awaitable);

            if (auth_resp[0] != 0x01) {
                throw std::runtime_error("Invalid SOCKS5 auth subnegotiation version: " +
                                         std::to_string(static_cast<int>(auth_resp[0])));
            }
            if (auth_resp[1] != 0x00) {
                throw std::runtime_error("SOCKS5 authentication failed with status code " +
                                         std::to_string(static_cast<int>(auth_resp[1])));
            }
        } else if (method_resp[1] != 0x00) {
            throw std::runtime_error("Unsupported SOCKS5 authentication method chosen by proxy: " +
                                     std::to_string(static_cast<int>(method_resp[1])));
        }

        // 3. Send SOCKS5 CONNECT command
        std::vector<uint8_t> connect_req;
        connect_req.push_back(0x05); // VER = 5
        connect_req.push_back(0x01); // CMD = 1 (CONNECT)
        connect_req.push_back(0x00); // RSV = 0

        boost::system::error_code ec;
        auto ip_addr = asio::ip::make_address(target_host, ec);
        if (!ec) {
            if (ip_addr.is_v4()) {
                connect_req.push_back(0x01); // ATYP = IPv4
                auto bytes = ip_addr.to_v4().to_bytes();
                connect_req.insert(connect_req.end(), bytes.begin(), bytes.end());
            } else if (ip_addr.is_v6()) {
                connect_req.push_back(0x04); // ATYP = IPv6
                auto bytes = ip_addr.to_v6().to_bytes();
                connect_req.insert(connect_req.end(), bytes.begin(), bytes.end());
            }
        } else {
            if (target_host.empty() || target_host.size() > 255) {
                throw std::invalid_argument("Target host domain length must be 1..255 bytes for SOCKS5");
            }
            connect_req.push_back(0x03); // ATYP = Domain name
            connect_req.push_back(static_cast<uint8_t>(target_host.size()));
            connect_req.insert(connect_req.end(), target_host.begin(), target_host.end());
        }

        // Port (network byte order / big-endian)
        connect_req.push_back(static_cast<uint8_t>((target_port >> 8) & 0xFF));
        connect_req.push_back(static_cast<uint8_t>(target_port & 0xFF));

        co_await asio::async_write(socket, asio::buffer(connect_req), asio::use_awaitable);

        // 4. Read SOCKS5 CONNECT response
        uint8_t resp_header[4] = {0, 0, 0, 0};
        co_await asio::async_read(socket, asio::buffer(resp_header, 4), asio::use_awaitable);

        if (resp_header[0] != 0x05) {
            throw std::runtime_error("Invalid SOCKS5 connect response version: " +
                                     std::to_string(static_cast<int>(resp_header[0])));
        }

        uint8_t rep = resp_header[1];
        if (rep != 0x00) {
            std::string reason;
            switch (rep) {
                case 0x01: reason = "general SOCKS server failure"; break;
                case 0x02: reason = "connection not allowed by ruleset"; break;
                case 0x03: reason = "network unreachable"; break;
                case 0x04: reason = "host unreachable"; break;
                case 0x05: reason = "connection refused"; break;
                case 0x06: reason = "TTL expired"; break;
                case 0x07: reason = "command not supported"; break;
                case 0x08: reason = "address type not supported"; break;
                default:   reason = "error code " + std::to_string(static_cast<int>(rep)); break;
            }
            throw std::runtime_error("SOCKS5 connect command failed: " + reason);
        }

        // Read and discard bound address + port to complete the protocol handshake
        uint8_t atyp = resp_header[3];
        if (atyp == 0x01) {
            // IPv4: 4 bytes address + 2 bytes port = 6 bytes
            uint8_t bnd[6];
            co_await asio::async_read(socket, asio::buffer(bnd, 6), asio::use_awaitable);
        } else if (atyp == 0x03) {
            // Domain: 1 byte len + len bytes + 2 bytes port
            uint8_t len = 0;
            co_await asio::async_read(socket, asio::buffer(&len, 1), asio::use_awaitable);
            std::vector<uint8_t> bnd(len + 2);
            co_await asio::async_read(socket, asio::buffer(bnd), asio::use_awaitable);
        } else if (atyp == 0x04) {
            // IPv6: 16 bytes address + 2 bytes port = 18 bytes
            uint8_t bnd[18];
            co_await asio::async_read(socket, asio::buffer(bnd, 18), asio::use_awaitable);
        } else {
            throw std::runtime_error("Unknown ATYP in SOCKS5 connect response: " +
                                     std::to_string(static_cast<int>(atyp)));
        }
    }

    // Performs HTTP CONNECT handshake over an already connected socket
    static awaitable<void> perform_http_handshake(
        tcp::socket& socket,
        const std::string& target_host,
        uint16_t target_port,
        const ProxyConfig& proxy)
    {
        if (target_host.empty()) {
            throw std::invalid_argument("Target host cannot be empty for HTTP CONNECT");
        }
        for (char c : target_host) {
            if (c == '\r' || c == '\n' || c == '\0' || static_cast<unsigned char>(c) < 32) {
                throw std::invalid_argument("Invalid control character in HTTP CONNECT target_host");
            }
        }
        for (char c : proxy.get_user()) {
            if (c == '\r' || c == '\n' || c == '\0') {
                throw std::invalid_argument("Invalid control character in proxy username");
            }
        }
        for (char c : proxy.get_pass()) {
            if (c == '\r' || c == '\n' || c == '\0') {
                throw std::invalid_argument("Invalid control character in proxy password");
            }
        }

        std::string host_formatted = target_host;
        if (host_formatted.find(':') != std::string::npos && host_formatted.front() != '[') {
            host_formatted = "[" + host_formatted + "]";
        }
        std::string host_port = host_formatted + ":" + std::to_string(target_port);
        std::string req = "CONNECT " + host_port + " HTTP/1.1\r\n" +
                          "Host: " + host_port + "\r\n";

        if (proxy.has_auth()) {
            std::string creds = proxy.get_user() + ":" + proxy.get_pass();
            req += "Proxy-Authorization: Basic " + detail::base64_encode(creds) + "\r\n";
        }
        req += "Proxy-Connection: Keep-Alive\r\n\r\n";

        co_await asio::async_write(socket, asio::buffer(req), asio::use_awaitable);

        // Read response until \r\n\r\n
        std::string response;
        char ch = 0;
        while (response.find("\r\n\r\n") == std::string::npos) {
            co_await asio::async_read(socket, asio::buffer(&ch, 1), asio::use_awaitable);
            response.push_back(ch);
            if (response.size() > 8192) {
                throw std::runtime_error("HTTP proxy response header too large");
            }
        }

        // Parse status line strictly (e.g. "HTTP/1.1 200 Connection established")
        auto line_end = response.find("\r\n");
        std::string status_line = (line_end != std::string::npos) ? response.substr(0, line_end) : response;
        if (status_line.rfind("HTTP/1.", 0) != 0 || status_line.size() < 12 || status_line[8] != ' ') {
            throw std::runtime_error("Invalid HTTP proxy response status line: " + status_line);
        }
        const std::string code_str = status_line.substr(9, 3);
        if (!std::isdigit(static_cast<unsigned char>(code_str[0])) ||
            !std::isdigit(static_cast<unsigned char>(code_str[1])) ||
            !std::isdigit(static_cast<unsigned char>(code_str[2])) ||
            (status_line.size() > 12 && status_line[12] != ' ')) {
            throw std::runtime_error("Invalid HTTP proxy status code: " + status_line);
        }
        const int status_code = std::stoi(code_str);
        if (status_code < 200 || status_code >= 300) {
            throw std::runtime_error("HTTP proxy CONNECT failed with status line: " + status_line);
        }
    }

    // Connects to proxy and executes the handshake for target host and port
    static awaitable<void> connect_and_handshake(
        tcp::socket& socket,
        const std::string& target_host,
        uint16_t target_port,
        const ProxyConfig& proxy)
    {
        tcp::resolver resolver(socket.get_executor());
        auto endpoints = co_await resolver.async_resolve(
            proxy.host, std::to_string(proxy.port), asio::use_awaitable);
        co_await asio::async_connect(socket, endpoints, asio::use_awaitable);

        if (proxy.type == ProxyType::Socks5) {
            co_await perform_socks5_handshake(socket, target_host, target_port, proxy);
        } else if (proxy.type == ProxyType::Http) {
            co_await perform_http_handshake(socket, target_host, target_port, proxy);
        } else {
            throw std::runtime_error("Unsupported proxy type");
        }
    }

    // Connects to proxy and performs handshake, returning the socket
    static awaitable<tcp::socket> connect(
        asio::io_context& io_context,
        const std::string& target_host,
        uint16_t target_port,
        const ProxyConfig& proxy)
    {
        tcp::socket socket(io_context);
        co_await connect_and_handshake(socket, target_host, target_port, proxy);
        co_return socket;
    }

    // Connects to target using configured proxy
    awaitable<void> connect(const std::string& target_host, uint16_t target_port) {
        if (!proxy_config_.has_value()) {
            throw std::runtime_error("Proxy configuration not set");
        }
        co_await connect_and_handshake(socket_, target_host, target_port, *proxy_config_);
    }

    // Connects to target using provided proxy
    awaitable<void> connect(const std::string& target_host, uint16_t target_port, const ProxyConfig& proxy) {
        proxy_config_ = proxy;
        co_await connect_and_handshake(socket_, target_host, target_port, proxy);
    }

private:
    tcp::socket socket_;
    std::optional<ProxyConfig> proxy_config_;
};

enum class TransportMode {
    Abridged,
    PaddedIntermediate
};

class TcpTransport {
public:
    static constexpr size_t kMaxPacketBytes = 32 * 1024 * 1024;

    explicit TcpTransport(asio::io_context& io_context, bool use_obfuscation = true)
        : socket_(io_context), use_obfuscation_(use_obfuscation),
          write_state_(std::make_shared<WriteLockState>()),
          alive_(std::make_shared<bool>(true)) {}

    explicit TcpTransport(tcp::socket socket, bool use_obfuscation = true)
        : socket_(std::move(socket)), use_obfuscation_(use_obfuscation),
          write_state_(std::make_shared<WriteLockState>()),
          alive_(std::make_shared<bool>(true)) {}

    ~TcpTransport() {
        if (alive_) *alive_ = false;
        disconnect();
    }

    TcpTransport(TcpTransport&& other) noexcept
        : socket_(std::move(other.socket_)),
          proxy_(std::move(other.proxy_)),
          use_obfuscation_(other.use_obfuscation_),
          mode_(other.mode_),
          encrypt_ctx_(other.encrypt_ctx_),
          decrypt_ctx_(other.decrypt_ctx_),
          write_state_(std::move(other.write_state_)),
          alive_(std::make_shared<bool>(true)) {
        if (other.alive_) *other.alive_ = false;
        other.encrypt_ctx_ = nullptr;
        other.decrypt_ctx_ = nullptr;
        other.write_state_ = std::make_shared<WriteLockState>();
        other.alive_ = std::make_shared<bool>(true);
    }

    TcpTransport& operator=(TcpTransport&& other) noexcept {
        if (this != &other) {
            if (alive_) *alive_ = false;
            disconnect();
            socket_ = std::move(other.socket_);
            proxy_ = std::move(other.proxy_);
            use_obfuscation_ = other.use_obfuscation_;
            mode_ = other.mode_;
            encrypt_ctx_ = other.encrypt_ctx_;
            decrypt_ctx_ = other.decrypt_ctx_;
            write_state_ = std::move(other.write_state_);
            alive_ = std::make_shared<bool>(true);
            if (other.alive_) *other.alive_ = false;
            other.encrypt_ctx_ = nullptr;
            other.decrypt_ctx_ = nullptr;
            other.write_state_ = std::make_shared<WriteLockState>();
            other.alive_ = std::make_shared<bool>(true);
        }
        return *this;
    }

    TcpTransport(const TcpTransport&) = delete;
    TcpTransport& operator=(const TcpTransport&) = delete;

    bool use_obfuscation() const { return use_obfuscation_; }
    void set_obfuscation(bool use_obfuscation) { use_obfuscation_ = use_obfuscation; }
    TransportMode transport_mode() const { return mode_; }
    void set_transport_mode(TransportMode mode) { mode_ = mode; }
    void set_proxy(ProxyConfig proxy) { proxy_ = std::move(proxy); }
    void clear_proxy() { proxy_.reset(); }
    const std::optional<ProxyConfig>& proxy() const { return proxy_; }
    bool is_open() const { return socket_.is_open() && !write_state_->closed; }

    tcp::socket& socket() { return socket_; }
    const tcp::socket& socket() const { return socket_; }

    // Connects to a Telegram Datacenter (optionally via proxy) and performs handshake.
    awaitable<void> connect(
        const std::string& host,
        uint16_t port,
        std::optional<ProxyConfig> proxy = std::nullopt)
    {
        auto alive = alive_;
        disconnect();
        auto state = std::make_shared<WriteLockState>();
        write_state_ = state;

        auto effective_proxy = proxy.has_value() ? proxy : proxy_;
        if (effective_proxy.has_value()) {
            if (effective_proxy->host.empty() || effective_proxy->port == 0) {
                throw std::invalid_argument("Invalid ProxyConfig: host and non-zero port required");
            }
        }

        try {
            if (effective_proxy.has_value()) {
                co_await ProxyTransport::connect_and_handshake(socket_, host, port, *effective_proxy);
            } else {
                tcp::resolver resolver(socket_.get_executor());
                auto endpoints = co_await resolver.async_resolve(host, std::to_string(port), asio::use_awaitable);
                if (!*alive) throw std::runtime_error("TcpTransport destroyed during resolve");
                co_await asio::async_connect(socket_, endpoints, asio::use_awaitable);
            }
            if (!*alive) throw std::runtime_error("TcpTransport destroyed during connect");

            boost::system::error_code nd_ec;
            socket_.set_option(tcp::no_delay(true), nd_ec);

            if (use_obfuscation_) {
                co_await init_obfuscation();
            } else if (mode_ == TransportMode::PaddedIntermediate) {
                const uint8_t tag[4] = {0xdd, 0xdd, 0xdd, 0xdd};
                co_await asio::async_write(socket_, asio::buffer(tag, 4), asio::use_awaitable);
            } else {
                uint8_t protocol_tag = 0xef;
                co_await asio::async_write(socket_, asio::buffer(&protocol_tag, 1), asio::use_awaitable);
            }
            if (!*alive) throw std::runtime_error("TcpTransport destroyed during handshake");
        } catch (...) {
            if (*alive && state == write_state_) disconnect();
            throw;
        }
    }

    awaitable<void> connect(const std::string& host, uint16_t port, const ProxyConfig& proxy) {
        co_await connect(host, port, std::optional<ProxyConfig>(proxy));
    }

    awaitable<void> init_obfuscation() {
        std::vector<uint8_t> init_bytes(64);
        while (true) {
            if (RAND_bytes(init_bytes.data(), 64) <= 0) {
                throw std::runtime_error("Failed to generate random bytes for Obfuscated2");
            }

            if (init_bytes[0] == 0xef || init_bytes[0] == 0xee || init_bytes[0] == 0xdd ||
                init_bytes[0] == 0x44 || init_bytes[0] == 0x00) {
                continue;
            }
            if (init_bytes[0] == 'P' && init_bytes[1] == 'O' && init_bytes[2] == 'S' && init_bytes[3] == 'T') continue;
            if (init_bytes[0] == 'G' && init_bytes[1] == 'E' && init_bytes[2] == 'T' && init_bytes[3] == ' ') continue;
            if (init_bytes[0] == 'H' && init_bytes[1] == 'E' && init_bytes[2] == 'A' && init_bytes[3] == 'D') continue;
            if (init_bytes[0] == 'O' && init_bytes[1] == 'P' && init_bytes[2] == 'T' && init_bytes[3] == 'I') continue;

            uint32_t first_word = static_cast<uint32_t>(init_bytes[0]) |
                                  (static_cast<uint32_t>(init_bytes[1]) << 8) |
                                  (static_cast<uint32_t>(init_bytes[2]) << 16) |
                                  (static_cast<uint32_t>(init_bytes[3]) << 24);
            if (first_word == 0x44444444U || first_word == 0xeeeeeeeeU) {
                continue;
            }

            uint32_t second_word = static_cast<uint32_t>(init_bytes[4]) |
                                   (static_cast<uint32_t>(init_bytes[5]) << 8) |
                                   (static_cast<uint32_t>(init_bytes[6]) << 16) |
                                   (static_cast<uint32_t>(init_bytes[7]) << 24);
            if (second_word == 0) {
                continue;
            }
            break;
        }

        const uint8_t tag = (mode_ == TransportMode::PaddedIntermediate) ? 0xdd : 0xef;
        init_bytes[56] = tag;
        init_bytes[57] = tag;
        init_bytes[58] = tag;
        init_bytes[59] = tag;

        std::vector<uint8_t> encrypt_key(init_bytes.begin() + 8, init_bytes.begin() + 40);
        std::vector<uint8_t> encrypt_iv(init_bytes.begin() + 40, init_bytes.begin() + 56);

        std::vector<uint8_t> rev_48(init_bytes.begin() + 8, init_bytes.begin() + 56);
        std::reverse(rev_48.begin(), rev_48.end());
        std::vector<uint8_t> decrypt_key(rev_48.begin(), rev_48.begin() + 32);
        std::vector<uint8_t> decrypt_iv(rev_48.begin() + 32, rev_48.begin() + 48);

        encrypt_ctx_ = EVP_CIPHER_CTX_new();
        if (!encrypt_ctx_) {
            throw std::runtime_error("Failed to allocate EVP encrypt context");
        }
        if (EVP_EncryptInit_ex(encrypt_ctx_, EVP_aes_256_ctr(), nullptr, encrypt_key.data(), encrypt_iv.data()) != 1) {
            cleanup_crypto();
            throw std::runtime_error("Failed to initialize EVP encrypt context");
        }

        decrypt_ctx_ = EVP_CIPHER_CTX_new();
        if (!decrypt_ctx_) {
            cleanup_crypto();
            throw std::runtime_error("Failed to allocate EVP decrypt context");
        }
        if (EVP_DecryptInit_ex(decrypt_ctx_, EVP_aes_256_ctr(), nullptr, decrypt_key.data(), decrypt_iv.data()) != 1) {
            cleanup_crypto();
            throw std::runtime_error("Failed to initialize EVP decrypt context");
        }

        std::vector<uint8_t> encrypted_init(64);
        int out_len = 0;
        if (EVP_EncryptUpdate(encrypt_ctx_, encrypted_init.data(), &out_len, init_bytes.data(), 64) != 1) {
            cleanup_crypto();
            throw std::runtime_error("Failed to encrypt Obfuscated2 handshake");
        }
        for (size_t i = 56; i < 64; ++i) {
            init_bytes[i] = encrypted_init[i];
        }

        co_await asio::async_write(socket_, asio::buffer(init_bytes.data(), 64), asio::use_awaitable);
    }

    // Sends a payload wrapped in Abridged format with strict FIFO serialized CTR encryption and socket writes.
    awaitable<void> send(const std::vector<uint8_t>& payload) {
        if (payload.size() % 4 != 0) {
            throw std::invalid_argument("MTProto payload size must be a multiple of 4");
        }
        if (payload.size() > kMaxPacketBytes || (payload.size() / 4) >= (1ULL << 24)) {
            throw std::invalid_argument("MTProto abridged payload exceeds maximum allowed size");
        }
        auto alive = alive_;
        auto state = write_state_;
        if (state->closed || !socket_.is_open()) {
            throw std::runtime_error("Transport is disconnected");
        }

        bool owns_lock = false;
        if (!state->locked) {
            state->locked = true;
            owns_lock = true;
        } else {
            auto waiter = std::make_shared<WriteWaiter>(socket_.get_executor());
            state->waiters.push_back(waiter);
            struct WaiterCleanup {
                std::shared_ptr<WriteLockState> st;
                std::shared_ptr<WriteWaiter> w;
                bool& owns;
                ~WaiterCleanup() {
                    if (!owns) {
                        w->abandoned = true;
                        // If unlock() already transferred lock ownership right as we cancelled, pass baton onward
                        if (w->granted) {
                            release_write_lock(st);
                        }
                    }
                }
            } wguard{state, waiter, owns_lock};

            boost::system::error_code ec;
            co_await waiter->timer.async_wait(asio::redirect_error(asio::use_awaitable, ec));
            if (waiter->granted) {
                owns_lock = true;
            }
        }

        struct WriteLockGuard {
            std::shared_ptr<WriteLockState> st;
            bool active;
            ~WriteLockGuard() {
                if (active) {
                    release_write_lock(st);
                }
            }
        } guard{state, owns_lock};

        if (!*alive || !owns_lock || state->closed || !socket_.is_open()) {
            throw std::runtime_error("Transport disconnected while waiting to send");
        }

        std::vector<uint8_t> packet;
        if (mode_ == TransportMode::PaddedIntermediate) {
            uint8_t rnd = 0;
            if (RAND_bytes(&rnd, 1) <= 0) rnd = 0;
            const size_t mask = (payload.size() >= 24) ? 0x0F : 0x03;
            const size_t pad_len = static_cast<size_t>(rnd) & mask;
            const uint32_t total_len = static_cast<uint32_t>(payload.size() + pad_len);
            packet.resize(4 + payload.size() + pad_len);
            packet[0] = static_cast<uint8_t>(total_len & 0xFF);
            packet[1] = static_cast<uint8_t>((total_len >> 8) & 0xFF);
            packet[2] = static_cast<uint8_t>((total_len >> 16) & 0xFF);
            packet[3] = static_cast<uint8_t>((total_len >> 24) & 0xFF);
            std::copy(payload.begin(), payload.end(), packet.begin() + 4);
            if (pad_len > 0) {
                (void)RAND_bytes(packet.data() + 4 + payload.size(), static_cast<int>(pad_len));
            }
        } else {
            const size_t length_words = payload.size() / 4;
            packet.reserve((length_words < 127 ? 1 : 4) + payload.size());

            if (length_words < 127) {
                packet.push_back(static_cast<uint8_t>(length_words));
            } else {
                packet.push_back(0x7f);
                packet.push_back(static_cast<uint8_t>(length_words & 0xFF));
                packet.push_back(static_cast<uint8_t>((length_words >> 8) & 0xFF));
                packet.push_back(static_cast<uint8_t>((length_words >> 16) & 0xFF));
            }
            packet.insert(packet.end(), payload.begin(), payload.end());
        }

        // Encrypt inside the serialized write lock so AES-CTR keystream matches TCP write order.
        if (use_obfuscation_ && encrypt_ctx_) {
            int out_len = 0;
            if (EVP_EncryptUpdate(encrypt_ctx_, packet.data(), &out_len, packet.data(), static_cast<int>(packet.size())) != 1) {
                throw std::runtime_error("Failed to encrypt packet with AES-256-CTR");
            }
        }

        co_await asio::async_write(socket_, asio::buffer(packet), asio::use_awaitable);
    }

    // Receives a payload wrapped in Abridged format.
    awaitable<std::vector<uint8_t>> receive() {
        auto alive = alive_;
        auto state = write_state_;
        try {
            if (mode_ == TransportMode::PaddedIntermediate) {
                uint8_t hdr[4]{};
                co_await asio::async_read(socket_, asio::buffer(hdr, 4), asio::use_awaitable);
                if (!*alive) throw std::runtime_error("TcpTransport destroyed during receive");
                if (use_obfuscation_ && decrypt_ctx_) {
                    int out_len = 0;
                    if (EVP_DecryptUpdate(decrypt_ctx_, hdr, &out_len, hdr, 4) != 1) {
                        throw std::runtime_error("Failed to decrypt PaddedIntermediate header");
                    }
                }
                const size_t total_len = static_cast<size_t>(hdr[0]) |
                                         (static_cast<size_t>(hdr[1]) << 8) |
                                         (static_cast<size_t>(hdr[2]) << 16) |
                                         (static_cast<size_t>(hdr[3]) << 24);
                if (total_len > kMaxPacketBytes + 15) {
                    throw std::runtime_error("PaddedIntermediate packet exceeds maximum allowed size");
                }
                std::vector<uint8_t> payload(total_len);
                if (total_len > 0) {
                    co_await asio::async_read(socket_, asio::buffer(payload), asio::use_awaitable);
                    if (!*alive) throw std::runtime_error("TcpTransport destroyed during receive");
                    if (use_obfuscation_ && decrypt_ctx_) {
                        int out_len = 0;
                        if (EVP_DecryptUpdate(decrypt_ctx_, payload.data(), &out_len, payload.data(), static_cast<int>(total_len)) != 1) {
                            throw std::runtime_error("Failed to decrypt PaddedIntermediate payload");
                        }
                    }
                }
                if (total_len >= 24) {
                    uint64_t akid = 0;
                    std::memcpy(&akid, payload.data(), 8);
                    if (akid != 0) {
                        const size_t pad = (total_len - 24) % 16;
                        payload.resize(total_len - pad);
                    } else {
                        uint32_t msg_len = 0;
                        std::memcpy(&msg_len, payload.data() + 16, 4);
                        if (static_cast<size_t>(msg_len) <= total_len - 20 && (total_len - (20 + msg_len)) < 16) {
                            payload.resize(20 + msg_len);
                        } else {
                            payload.resize(total_len - (total_len % 4));
                        }
                    }
                } else {
                    payload.resize(total_len - (total_len % 4));
                }
                co_return payload;
            }

            uint8_t first_byte = 0;
            co_await asio::async_read(socket_, asio::buffer(&first_byte, 1), asio::use_awaitable);
            if (!*alive) throw std::runtime_error("TcpTransport destroyed during receive");

            if (use_obfuscation_ && decrypt_ctx_) {
                int out_len = 0;
                if (EVP_DecryptUpdate(decrypt_ctx_, &first_byte, &out_len, &first_byte, 1) != 1) {
                    throw std::runtime_error("Failed to decrypt first byte with AES-256-CTR");
                }
            }

            size_t length_words = 0;
            if (first_byte < 127) {
                length_words = first_byte;
            } else if (first_byte == 127) {
                uint8_t length_bytes[3]{};
                co_await asio::async_read(socket_, asio::buffer(length_bytes, 3), asio::use_awaitable);
                if (!*alive) throw std::runtime_error("TcpTransport destroyed during receive");
                if (use_obfuscation_ && decrypt_ctx_) {
                    int out_len = 0;
                    if (EVP_DecryptUpdate(decrypt_ctx_, length_bytes, &out_len, length_bytes, 3) != 1) {
                        throw std::runtime_error("Failed to decrypt length header with AES-256-CTR");
                    }
                }
                length_words = static_cast<size_t>(length_bytes[0]) |
                               (static_cast<size_t>(length_bytes[1]) << 8) |
                               (static_cast<size_t>(length_bytes[2]) << 16);
            } else {
                throw std::runtime_error("Invalid abridged packet length header");
            }

            const size_t length_bytes = length_words * 4;
            if (length_bytes > kMaxPacketBytes) {
                throw std::runtime_error("Abridged packet exceeds maximum allowed size");
            }
            std::vector<uint8_t> payload(length_bytes);
            if (length_bytes > 0) {
                co_await asio::async_read(socket_, asio::buffer(payload), asio::use_awaitable);
                if (!*alive) throw std::runtime_error("TcpTransport destroyed during receive");

                if (use_obfuscation_ && decrypt_ctx_) {
                    int out_len = 0;
                    if (EVP_DecryptUpdate(decrypt_ctx_, payload.data(), &out_len, payload.data(), static_cast<int>(length_bytes)) != 1) {
                        throw std::runtime_error("Failed to decrypt payload with AES-256-CTR");
                    }
                }
            }

            co_return payload;
        } catch (...) {
            if (*alive && state == write_state_) disconnect();
            throw;
        }
    }

    void disconnect() {
        if (write_state_) {
            write_state_->closed = true;
            while (!write_state_->waiters.empty()) {
                auto w = std::move(write_state_->waiters.front());
                write_state_->waiters.pop_front();
                w->abandoned = true;
                w->timer.cancel();
            }
        }
        cleanup_crypto();
        if (socket_.is_open()) {
            boost::system::error_code ec;
            socket_.close(ec);
        }
    }

private:
    struct WriteWaiter {
        asio::steady_timer timer;
        bool granted = false;
        bool abandoned = false;
        explicit WriteWaiter(const asio::any_io_executor& ex)
            : timer(ex, asio::steady_timer::time_point::max()) {}
    };

    struct WriteLockState {
        bool locked = false;
        bool closed = false;
        std::deque<std::shared_ptr<WriteWaiter>> waiters;
    };

    static void release_write_lock(const std::shared_ptr<WriteLockState>& st) {
        while (!st->waiters.empty()) {
            auto w = std::move(st->waiters.front());
            st->waiters.pop_front();
            if (!w->abandoned) {
                w->granted = true;
                w->timer.cancel();
                return;
            }
        }
        st->locked = false;
    }

    void cleanup_crypto() noexcept {
        if (encrypt_ctx_) {
            EVP_CIPHER_CTX_free(encrypt_ctx_);
            encrypt_ctx_ = nullptr;
        }
        if (decrypt_ctx_) {
            EVP_CIPHER_CTX_free(decrypt_ctx_);
            decrypt_ctx_ = nullptr;
        }
    }

    tcp::socket socket_;
    std::optional<ProxyConfig> proxy_;
    bool use_obfuscation_{true};
    TransportMode mode_{TransportMode::Abridged};
    EVP_CIPHER_CTX* encrypt_ctx_{nullptr};
    EVP_CIPHER_CTX* decrypt_ctx_{nullptr};
    std::shared_ptr<WriteLockState> write_state_;
    std::shared_ptr<bool> alive_;
};

} // namespace auragram::net
