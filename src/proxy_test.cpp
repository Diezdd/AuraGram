#include <iostream>
#include <cstdlib>
#ifndef AURAGRAM_CHECK
#define AURAGRAM_CHECK(expr) do { if (!(expr)) { std::cerr << "AURAGRAM_CHECK failed at " << __FILE__ << ":" << __LINE__ << ": " #expr "\n"; std::abort(); } } while(0)
#endif

#include <thread>
#include <chrono>
#include <boost/asio.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/use_awaitable.hpp>
#include "auragram/net/tcp_transport.hpp"

using boost::asio::awaitable;
using boost::asio::co_spawn;
using boost::asio::detached;
using boost::asio::use_awaitable;
using boost::asio::ip::tcp;
namespace asio = boost::asio;
using namespace auragram::net;

// Mock SOCKS5 server
awaitable<void> mock_socks5_server(
    tcp::acceptor& acceptor,
    bool require_auth,
    std::string expected_user,
    std::string expected_pass,
    bool simulate_failure = false)
{
    tcp::socket sock = co_await acceptor.async_accept(use_awaitable);

    // 1. Read greeting
    uint8_t ver = 0;
    co_await asio::async_read(sock, asio::buffer(&ver, 1), use_awaitable);
    AURAGRAM_CHECK(ver == 5);
    uint8_t nmethods = 0;
    co_await asio::async_read(sock, asio::buffer(&nmethods, 1), use_awaitable);
    std::vector<uint8_t> methods(nmethods);
    co_await asio::async_read(sock, asio::buffer(methods), use_awaitable);

    if (require_auth) {
        bool has_user_pass = false;
        for (auto m : methods) {
            if (m == 0x02) has_user_pass = true;
        }
        if (!has_user_pass) {
            uint8_t reject[2] = {0x05, 0xFF};
            co_await asio::async_write(sock, asio::buffer(reject, 2), use_awaitable);
            co_return;
        }
        uint8_t select_auth[2] = {0x05, 0x02};
        co_await asio::async_write(sock, asio::buffer(select_auth, 2), use_awaitable);

        // Subnegotiation
        uint8_t sub_ver = 0;
        co_await asio::async_read(sock, asio::buffer(&sub_ver, 1), use_awaitable);
        AURAGRAM_CHECK(sub_ver == 1);
        uint8_t ulen = 0;
        co_await asio::async_read(sock, asio::buffer(&ulen, 1), use_awaitable);
        std::string uname(ulen, ' ');
        co_await asio::async_read(sock, asio::buffer(uname.data(), ulen), use_awaitable);
        uint8_t plen = 0;
        co_await asio::async_read(sock, asio::buffer(&plen, 1), use_awaitable);
        std::string pass(plen, ' ');
        co_await asio::async_read(sock, asio::buffer(pass.data(), plen), use_awaitable);

        if (uname != expected_user || pass != expected_pass) {
            uint8_t auth_fail[2] = {0x01, 0x01};
            co_await asio::async_write(sock, asio::buffer(auth_fail, 2), use_awaitable);
            co_return;
        }
        uint8_t auth_ok[2] = {0x01, 0x00};
        co_await asio::async_write(sock, asio::buffer(auth_ok, 2), use_awaitable);
    } else {
        uint8_t select_no_auth[2] = {0x05, 0x00};
        co_await asio::async_write(sock, asio::buffer(select_no_auth, 2), use_awaitable);
    }

    // Read CONNECT
    uint8_t conn_req_hdr[4];
    co_await asio::async_read(sock, asio::buffer(conn_req_hdr, 4), use_awaitable);
    AURAGRAM_CHECK(conn_req_hdr[0] == 5);
    AURAGRAM_CHECK(conn_req_hdr[1] == 1); // CMD=CONNECT
    AURAGRAM_CHECK(conn_req_hdr[2] == 0); // RSV
    uint8_t atyp = conn_req_hdr[3];
    if (atyp == 1) { // IPv4
        uint8_t addr_port[6];
        co_await asio::async_read(sock, asio::buffer(addr_port, 6), use_awaitable);
    } else if (atyp == 3) { // Domain
        uint8_t dlen = 0;
        co_await asio::async_read(sock, asio::buffer(&dlen, 1), use_awaitable);
        std::vector<uint8_t> rest(dlen + 2);
        co_await asio::async_read(sock, asio::buffer(rest), use_awaitable);
    }

    if (simulate_failure) {
        uint8_t fail_rep[10] = {0x05, 0x05, 0x00, 0x01, 0, 0, 0, 0, 0, 0}; // 0x05 = Connection refused
        co_await asio::async_write(sock, asio::buffer(fail_rep, 10), use_awaitable);
        co_return;
    }

    // Success response: BND.ADDR 0.0.0.0:0
    uint8_t succ_rep[10] = {0x05, 0x00, 0x00, 0x01, 127, 0, 0, 1, 0x04, 0x38};
    co_await asio::async_write(sock, asio::buffer(succ_rep, 10), use_awaitable);

    // Verify Abridged tag 0xef is received!
    uint8_t tag = 0;
    co_await asio::async_read(sock, asio::buffer(&tag, 1), use_awaitable);
    AURAGRAM_CHECK(tag == 0xef);

    // Echo a dummy packet
    uint8_t len = 0;
    co_await asio::async_read(sock, asio::buffer(&len, 1), use_awaitable);
    std::vector<uint8_t> echo_data(len * 4);
    co_await asio::async_read(sock, asio::buffer(echo_data), use_awaitable);
    
    // Send it back
    co_await asio::async_write(sock, asio::buffer(&len, 1), use_awaitable);
    co_await asio::async_write(sock, asio::buffer(echo_data), use_awaitable);
}

// Mock HTTP proxy server
awaitable<void> mock_http_server(
    tcp::acceptor& acceptor,
    bool require_auth,
    std::string expected_creds_b64)
{
    tcp::socket sock = co_await acceptor.async_accept(use_awaitable);

    std::string req;
    char ch = 0;
    while (req.find("\r\n\r\n") == std::string::npos) {
        co_await asio::async_read(sock, asio::buffer(&ch, 1), use_awaitable);
        req.push_back(ch);
    }

    AURAGRAM_CHECK(req.rfind("CONNECT ", 0) == 0);
    if (require_auth) {
        std::string expected_hdr = "Proxy-Authorization: Basic " + expected_creds_b64;
        if (req.find(expected_hdr) == std::string::npos) {
            std::string resp = "HTTP/1.1 407 Proxy Authentication Required\r\n\r\n";
            co_await asio::async_write(sock, asio::buffer(resp), use_awaitable);
            co_return;
        }
    }

    std::string resp = "HTTP/1.1 200 Connection Established\r\n\r\n";
    co_await asio::async_write(sock, asio::buffer(resp), use_awaitable);

    // Verify Abridged tag 0xef
    uint8_t tag = 0;
    co_await asio::async_read(sock, asio::buffer(&tag, 1), use_awaitable);
    AURAGRAM_CHECK(tag == 0xef);

    // Echo packet
    uint8_t len = 0;
    co_await asio::async_read(sock, asio::buffer(&len, 1), use_awaitable);
    std::vector<uint8_t> echo_data(len * 4);
    co_await asio::async_read(sock, asio::buffer(echo_data), use_awaitable);
    co_await asio::async_write(sock, asio::buffer(&len, 1), use_awaitable);
    co_await asio::async_write(sock, asio::buffer(echo_data), use_awaitable);
}

awaitable<void> handle_obfuscated_stream(tcp::socket sock) {
    std::vector<uint8_t> header(64);
    co_await asio::async_read(sock, asio::buffer(header.data(), 64), use_awaitable);

    AURAGRAM_CHECK(header[0] != 0xef);

    std::vector<uint8_t> server_dec_key(header.begin() + 8, header.begin() + 40);
    std::vector<uint8_t> server_dec_iv(header.begin() + 40, header.begin() + 56);

    std::vector<uint8_t> rev_48(header.begin() + 8, header.begin() + 56);
    std::reverse(rev_48.begin(), rev_48.end());
    std::vector<uint8_t> server_enc_key(rev_48.begin(), rev_48.begin() + 32);
    std::vector<uint8_t> server_enc_iv(rev_48.begin() + 32, rev_48.begin() + 48);

    EVP_CIPHER_CTX* dec_ctx = EVP_CIPHER_CTX_new();
    AURAGRAM_CHECK(EVP_DecryptInit_ex(dec_ctx, EVP_aes_256_ctr(), nullptr, server_dec_key.data(), server_dec_iv.data()) == 1);

    EVP_CIPHER_CTX* enc_ctx = EVP_CIPHER_CTX_new();
    AURAGRAM_CHECK(EVP_EncryptInit_ex(enc_ctx, EVP_aes_256_ctr(), nullptr, server_enc_key.data(), server_enc_iv.data()) == 1);

    std::vector<uint8_t> decrypted_header(64);
    int out_len = 0;
    AURAGRAM_CHECK(EVP_DecryptUpdate(dec_ctx, decrypted_header.data(), &out_len, header.data(), 64) == 1);

    AURAGRAM_CHECK(decrypted_header[56] == 0xef);
    AURAGRAM_CHECK(decrypted_header[57] == 0xef);
    AURAGRAM_CHECK(decrypted_header[58] == 0xef);
    AURAGRAM_CHECK(decrypted_header[59] == 0xef);

    uint8_t enc_len = 0;
    co_await asio::async_read(sock, asio::buffer(&enc_len, 1), use_awaitable);
    uint8_t len = 0;
    AURAGRAM_CHECK(EVP_DecryptUpdate(dec_ctx, &len, &out_len, &enc_len, 1) == 1);

    std::vector<uint8_t> enc_payload(len * 4);
    co_await asio::async_read(sock, asio::buffer(enc_payload.data(), enc_payload.size()), use_awaitable);
    std::vector<uint8_t> payload(enc_payload.size());
    AURAGRAM_CHECK(EVP_DecryptUpdate(dec_ctx, payload.data(), &out_len, enc_payload.data(), enc_payload.size()) == 1);

    std::vector<uint8_t> resp;
    resp.push_back(len);
    resp.insert(resp.end(), payload.begin(), payload.end());

    std::vector<uint8_t> enc_resp(resp.size());
    AURAGRAM_CHECK(EVP_EncryptUpdate(enc_ctx, enc_resp.data(), &out_len, resp.data(), static_cast<int>(resp.size())) == 1);
    co_await asio::async_write(sock, asio::buffer(enc_resp.data(), enc_resp.size()), use_awaitable);

    EVP_CIPHER_CTX_free(dec_ctx);
    EVP_CIPHER_CTX_free(enc_ctx);
}

awaitable<void> mock_obfuscated_server(tcp::acceptor& acceptor) {
    tcp::socket sock = co_await acceptor.async_accept(use_awaitable);
    co_await handle_obfuscated_stream(std::move(sock));
}

awaitable<void> mock_socks5_obfuscated_server(tcp::acceptor& acceptor) {
    tcp::socket sock = co_await acceptor.async_accept(use_awaitable);

    // Read greeting
    uint8_t ver = 0;
    co_await asio::async_read(sock, asio::buffer(&ver, 1), use_awaitable);
    AURAGRAM_CHECK(ver == 5);
    uint8_t nmethods = 0;
    co_await asio::async_read(sock, asio::buffer(&nmethods, 1), use_awaitable);
    std::vector<uint8_t> methods(nmethods);
    co_await asio::async_read(sock, asio::buffer(methods), use_awaitable);

    uint8_t select_auth[2] = {0x05, 0x00};
    co_await asio::async_write(sock, asio::buffer(select_auth, 2), use_awaitable);

    // Read connect req
    uint8_t req_header[4];
    co_await asio::async_read(sock, asio::buffer(req_header, 4), use_awaitable);
    AURAGRAM_CHECK(req_header[0] == 0x05);
    AURAGRAM_CHECK(req_header[1] == 0x01);

    if (req_header[3] == 0x01) {
        uint8_t addr_port[6];
        co_await asio::async_read(sock, asio::buffer(addr_port, 6), use_awaitable);
    } else if (req_header[3] == 0x03) {
        uint8_t domain_len = 0;
        co_await asio::async_read(sock, asio::buffer(&domain_len, 1), use_awaitable);
        std::vector<uint8_t> domain_port(domain_len + 2);
        co_await asio::async_read(sock, asio::buffer(domain_port), use_awaitable);
    }

    uint8_t succ_rep[10] = {0x05, 0x00, 0x00, 0x01, 127, 0, 0, 1, 0x04, 0x38};
    co_await asio::async_write(sock, asio::buffer(succ_rep, 10), use_awaitable);

    co_await handle_obfuscated_stream(std::move(sock));
}

int main() {
    std::cout << "Running Proxy Transport tests..." << std::endl;

    // Test 1: SOCKS5 no auth
    {
        asio::io_context ctx;
        tcp::acceptor server(ctx, tcp::endpoint(tcp::v4(), 0));
        uint16_t proxy_port = server.local_endpoint().port();

        co_spawn(ctx, mock_socks5_server(server, false, "", ""), detached);

        bool client_ok = false;
        co_spawn(ctx, [&]() -> awaitable<void> {
            TcpTransport transport(ctx, false);
            ProxyConfig proxy{"127.0.0.1", proxy_port};
            co_await transport.connect("149.154.167.50", 443, proxy);

            std::vector<uint8_t> data = {1, 2, 3, 4};
            co_await transport.send(data);
            auto received = co_await transport.receive();
            AURAGRAM_CHECK(received == data);
            client_ok = true;
        }, detached);

        ctx.run();
        AURAGRAM_CHECK(client_ok);
        std::cout << "Test 1 passed: SOCKS5 without auth" << std::endl;
    }

    // Test 2: SOCKS5 with auth
    {
        asio::io_context ctx;
        tcp::acceptor server(ctx, tcp::endpoint(tcp::v4(), 0));
        uint16_t proxy_port = server.local_endpoint().port();

        co_spawn(ctx, mock_socks5_server(server, true, "tguser", "secret123"), detached);

        bool client_ok = false;
        co_spawn(ctx, [&]() -> awaitable<void> {
            TcpTransport transport(ctx, false);
            ProxyConfig proxy{"127.0.0.1", proxy_port, "tguser", "secret123"};
            co_await transport.connect("telegram.org", 443, proxy);

            std::vector<uint8_t> data = {10, 20, 30, 40};
            co_await transport.send(data);
            auto received = co_await transport.receive();
            AURAGRAM_CHECK(received == data);
            client_ok = true;
        }, detached);

        ctx.run();
        AURAGRAM_CHECK(client_ok);
        std::cout << "Test 2 passed: SOCKS5 with auth" << std::endl;
    }

    // Test 3: SOCKS5 auth failure
    {
        asio::io_context ctx;
        tcp::acceptor server(ctx, tcp::endpoint(tcp::v4(), 0));
        uint16_t proxy_port = server.local_endpoint().port();

        co_spawn(ctx, mock_socks5_server(server, true, "tguser", "secret123"), detached);

        bool caught = false;
        co_spawn(ctx, [&]() -> awaitable<void> {
            TcpTransport transport(ctx, false);
            ProxyConfig proxy{"127.0.0.1", proxy_port, "tguser", "wrongpass"};
            try {
                co_await transport.connect("149.154.167.50", 443, proxy);
            } catch (const std::exception& e) {
                caught = true;
                std::cout << "Expected auth exception caught: " << e.what() << std::endl;
            }
        }, detached);

        ctx.run();
        AURAGRAM_CHECK(caught);
        std::cout << "Test 3 passed: SOCKS5 auth failure handled correctly" << std::endl;
    }

    // Test 4: SOCKS5 server refused connection (REP != 0)
    {
        asio::io_context ctx;
        tcp::acceptor server(ctx, tcp::endpoint(tcp::v4(), 0));
        uint16_t proxy_port = server.local_endpoint().port();

        co_spawn(ctx, mock_socks5_server(server, false, "", "", true), detached);

        bool caught = false;
        co_spawn(ctx, [&]() -> awaitable<void> {
            TcpTransport transport(ctx, false);
            ProxyConfig proxy{"127.0.0.1", proxy_port};
            try {
                co_await transport.connect("149.154.167.50", 443, proxy);
            } catch (const std::exception& e) {
                caught = true;
                std::cout << "Expected rejection exception caught: " << e.what() << std::endl;
            }
        }, detached);

        ctx.run();
        AURAGRAM_CHECK(caught);
        std::cout << "Test 4 passed: SOCKS5 connect rejection handled correctly" << std::endl;
    }

    // Test 5: HTTP CONNECT proxy with auth
    {
        asio::io_context ctx;
        tcp::acceptor server(ctx, tcp::endpoint(tcp::v4(), 0));
        uint16_t proxy_port = server.local_endpoint().port();

        std::string expected_b64 = detail::base64_encode("myuser:mypass");
        co_spawn(ctx, mock_http_server(server, true, expected_b64), detached);

        bool client_ok = false;
        co_spawn(ctx, [&]() -> awaitable<void> {
            TcpTransport transport(ctx, false);
            auto proxy = ProxyConfig::http("127.0.0.1", proxy_port, "myuser", "mypass");
            co_await transport.connect("149.154.167.50", 443, proxy);

            std::vector<uint8_t> data = {5, 6, 7, 8};
            co_await transport.send(data);
            auto received = co_await transport.receive();
            AURAGRAM_CHECK(received == data);
            client_ok = true;
        }, detached);

        ctx.run();
        AURAGRAM_CHECK(client_ok);
        std::cout << "Test 5 passed: HTTP CONNECT proxy with auth" << std::endl;
    }

    // Test 6: Standalone ProxyTransport::connect returning socket
    {
        asio::io_context ctx;
        tcp::acceptor server(ctx, tcp::endpoint(tcp::v4(), 0));
        uint16_t proxy_port = server.local_endpoint().port();

        co_spawn(ctx, mock_socks5_server(server, false, "", ""), detached);

        bool client_ok = false;
        co_spawn(ctx, [&]() -> awaitable<void> {
            ProxyConfig proxy{"127.0.0.1", proxy_port};
            tcp::socket sock = co_await ProxyTransport::connect(ctx, "149.154.167.50", 443, proxy);
            AURAGRAM_CHECK(sock.is_open());
            
            // Pass connected socket to TcpTransport
            TcpTransport transport(std::move(sock), false);
            // Send MTProto abridged tag over it
            uint8_t tag = 0xef;
            co_await asio::async_write(transport.socket(), asio::buffer(&tag, 1), use_awaitable);

            std::vector<uint8_t> data = {9, 9, 9, 9};
            co_await transport.send(data);
            auto received = co_await transport.receive();
            AURAGRAM_CHECK(received == data);
            client_ok = true;
        }, detached);

        ctx.run();
        AURAGRAM_CHECK(client_ok);
        std::cout << "Test 6 passed: ProxyTransport returns socket and MTProto flows" << std::endl;
    }

    // Test 7: TcpTransport::set_proxy
    {
        asio::io_context ctx;
        tcp::acceptor server(ctx, tcp::endpoint(tcp::v4(), 0));
        uint16_t proxy_port = server.local_endpoint().port();

        co_spawn(ctx, mock_socks5_server(server, false, "", ""), detached);

        bool client_ok = false;
        co_spawn(ctx, [&]() -> awaitable<void> {
            TcpTransport transport(ctx, false);
            transport.set_proxy(ProxyConfig{"127.0.0.1", proxy_port});
            co_await transport.connect("149.154.167.50", 443);

            std::vector<uint8_t> data = {12, 34, 56, 78};
            co_await transport.send(data);
            auto received = co_await transport.receive();
            AURAGRAM_CHECK(received == data);
            client_ok = true;
        }, detached);

        ctx.run();
        AURAGRAM_CHECK(client_ok);
        std::cout << "Test 7 passed: TcpTransport::set_proxy works" << std::endl;
    }

    // Test 8: Obfuscated2 transport direct (default use_obfuscation=true)
    {
        asio::io_context ctx;
        tcp::acceptor server(ctx, tcp::endpoint(tcp::v4(), 0));
        uint16_t port = server.local_endpoint().port();

        co_spawn(ctx, mock_obfuscated_server(server), detached);

        bool client_ok = false;
        co_spawn(ctx, [&]() -> awaitable<void> {
            TcpTransport transport(ctx); // defaults to use_obfuscation = true
            AURAGRAM_CHECK(transport.use_obfuscation() == true);
            co_await transport.connect("127.0.0.1", port);

            std::vector<uint8_t> data = {11, 22, 33, 44};
            co_await transport.send(data);
            auto received = co_await transport.receive();
            AURAGRAM_CHECK(received == data);
            client_ok = true;
        }, detached);

        ctx.run();
        AURAGRAM_CHECK(client_ok);
        std::cout << "Test 8 passed: Obfuscated2 transport direct with default use_obfuscation=true" << std::endl;
    }

    // Test 9: Obfuscated2 transport over SOCKS5 proxy
    {
        asio::io_context ctx;
        tcp::acceptor server(ctx, tcp::endpoint(tcp::v4(), 0));
        uint16_t proxy_port = server.local_endpoint().port();

        co_spawn(ctx, mock_socks5_obfuscated_server(server), detached);

        bool client_ok = false;
        co_spawn(ctx, [&]() -> awaitable<void> {
            TcpTransport transport(ctx); // defaults to use_obfuscation = true
            ProxyConfig proxy{"127.0.0.1", proxy_port};
            co_await transport.connect("149.154.167.50", 443, proxy);

            std::vector<uint8_t> data = {55, 66, 77, 88};
            co_await transport.send(data);
            auto received = co_await transport.receive();
            AURAGRAM_CHECK(received == data);
            client_ok = true;
        }, detached);

        ctx.run();
        AURAGRAM_CHECK(client_ok);
        std::cout << "Test 9 passed: Obfuscated2 transport over SOCKS5 proxy" << std::endl;
    }

    std::cout << "All 9 tests passed successfully!" << std::endl;
    return 0;
}
