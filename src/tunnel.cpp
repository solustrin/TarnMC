#include "tunnel.hpp"
#include "../third_party/json.hpp"

#include <cstring>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using sock_t = SOCKET;
static constexpr sock_t INVALID_SOCK = INVALID_SOCKET;
static void close_sock(sock_t s) { if (s != INVALID_SOCKET) closesocket(s); }
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using sock_t = int;
static constexpr sock_t INVALID_SOCK = -1;
static void close_sock(sock_t s) { if (s >= 0) close(s); }
#endif

namespace tarn {

using json = nlohmann::json;

namespace {

constexpr const char* BORE_CONTROL_PORT = "7835";

sock_t tcp_connect(const std::string& host, const std::string& port) {
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res) {
        return INVALID_SOCK;
    }
    sock_t s = INVALID_SOCK;
    for (addrinfo* p = res; p; p = p->ai_next) {
        s = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (s == INVALID_SOCK) continue;
        if (connect(s, p->ai_addr, (int)p->ai_addrlen) == 0) break;
        close_sock(s);
        s = INVALID_SOCK;
    }
    freeaddrinfo(res);
    return s;
}

bool send_all(sock_t s, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = (int)send(s, data + sent, (int)(len - sent), 0);
        if (n <= 0) return false;
        sent += (size_t)n;
    }
    return true;
}

bool send_bore_frame(sock_t s, const json& msg) {
    std::string payload = msg.dump();
    payload.push_back('\0');
    return send_all(s, payload.data(), payload.size());
}

bool recv_bore_frame(sock_t s, std::string& buf, json& out) {
    while (true) {
        size_t nul = buf.find('\0');
        if (nul != std::string::npos) {
            std::string frame = buf.substr(0, nul);
            buf.erase(0, nul + 1);
            if (frame.empty()) continue;
            try {
                out = json::parse(frame);
                return true;
            } catch (...) {
                return false;
            }
        }
        char tmp[512];
        int n = (int)recv(s, tmp, sizeof(tmp), 0);
        if (n <= 0) return false;
        buf.append(tmp, (size_t)n);
        if (buf.size() > 8192) return false;
    }
}

void pipe_one_way(sock_t from, sock_t to) {
    char buf[16384];
    while (true) {
        int n = (int)recv(from, buf, sizeof(buf), 0);
        if (n <= 0) break;
        if (!send_all(to, buf, (size_t)n)) break;
    }
#ifdef _WIN32
    shutdown(to, SD_SEND);
#else
    shutdown(to, SHUT_WR);
#endif
}

void handle_forwarded_connection(std::string relay_host, std::string conn_uuid, uint16_t local_port) {
    sock_t remote = tcp_connect(relay_host, BORE_CONTROL_PORT);
    if (remote == INVALID_SOCK) return;
    if (!send_bore_frame(remote, json{{"Accept", conn_uuid}})) {
        close_sock(remote);
        return;
    }
    sock_t local = tcp_connect("127.0.0.1", std::to_string(local_port));
    if (local == INVALID_SOCK) {
        close_sock(remote);
        return;
    }
    std::thread t1(pipe_one_way, remote, local);
    pipe_one_way(local, remote);
    if (t1.joinable()) t1.join();
    close_sock(local);
    close_sock(remote);
}

} // namespace

void PublicTunnel::start(uint16_t local_port, const std::string& relay_host, EventCallback cb) {
    stop();

    std::string host = relay_host.empty() ? "bore.pub" : relay_host;
    {
        std::lock_guard<std::mutex> lk(mu_);
        local_port_ = local_port;
        public_address_ = std::nullopt;
    }
    running_.store(true);

    worker_ = std::thread([this, local_port, host, cb]() {
        auto emit = [&](const std::string& line) {
            if (cb) cb(status(), line);
        };

        emit("[Public Tunnel] Connecting to " + host + ":7835 (forwarding local port " + std::to_string(local_port) + ")...");

        sock_t ctrl = tcp_connect(host, BORE_CONTROL_PORT);
        if (ctrl == INVALID_SOCK) {
            running_.store(false);
            emit("[Public Tunnel] Failed connecting to " + host + ":7835. Check your internet or firewall.");
            return;
        }
        {
            std::lock_guard<std::mutex> lk(mu_);
            ctrl_sock_ = (intptr_t)ctrl;
        }

        if (!send_bore_frame(ctrl, json{{"Hello", 0}})) {
            close_sock(ctrl);
            running_.store(false);
            emit("[Public Tunnel] Failed sending handshake.");
            return;
        }

        std::string rx_buf;
        json frame;
        if (!recv_bore_frame(ctrl, rx_buf, frame)) {
            close_sock(ctrl);
            running_.store(false);
            emit("[Public Tunnel] Relay closed connection during handshake.");
            return;
        }

        if (frame.is_object() && frame.contains("Error")) {
            close_sock(ctrl);
            running_.store(false);
            emit("[Public Tunnel] Relay error: " + frame["Error"].get<std::string>());
            return;
        }

        if (!frame.is_object() || !frame.contains("Hello")) {
            close_sock(ctrl);
            running_.store(false);
            emit("[Public Tunnel] Unexpected relay response: " + frame.dump());
            return;
        }

        uint16_t remote_port = frame["Hello"].get<uint16_t>();
        std::string pub_addr = host + ":" + std::to_string(remote_port);
        {
            std::lock_guard<std::mutex> lk(mu_);
            public_address_ = pub_addr;
        }
        emit("[Public Tunnel] Live! Friends can join at: " + pub_addr);

        while (running_.load()) {
            json msg;
            if (!recv_bore_frame(ctrl, rx_buf, msg)) break;
            if (msg.is_object() && msg.contains("Connection") && msg["Connection"].is_string()) {
                std::string cid = msg["Connection"].get<std::string>();
                std::thread(handle_forwarded_connection, host, cid, local_port).detach();
            } else if (msg.is_object() && msg.contains("Error")) {
                emit("[Public Tunnel] Error: " + msg["Error"].get<std::string>());
                break;
            }
        }

        close_sock(ctrl);
        {
            std::lock_guard<std::mutex> lk(mu_);
            ctrl_sock_ = -1;
            public_address_ = std::nullopt;
        }
        running_.store(false);
        emit("[Public Tunnel] Tunnel closed.");
    });
}

void PublicTunnel::stop() {
    running_.store(false);
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (ctrl_sock_ != -1) {
            close_sock((sock_t)ctrl_sock_);
            ctrl_sock_ = -1;
        }
        public_address_ = std::nullopt;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
}

TunnelStatus PublicTunnel::status() const {
    std::lock_guard<std::mutex> lk(mu_);
    return TunnelStatus{running_.load(), local_port_, public_address_};
}

} // namespace tarn
