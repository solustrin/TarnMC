#include "tunnel.hpp"
#include "platform.hpp"
#include "../third_party/json.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <regex>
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
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
using sock_t = int;
static constexpr sock_t INVALID_SOCK = -1;
static void close_sock(sock_t s) { if (s >= 0) close(s); }
#endif

namespace tarn {

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace {

constexpr const char* BORE_DEFAULT_PORT = "7835";

std::string trim_copy(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace((unsigned char)s[a])) ++a;
    size_t b = s.size();
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

std::string strip_ansi(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\x1b' && i + 1 < s.size()) {
            if (s[i + 1] == '[') {
                i += 2;
                while (i < s.size() && !(s[i] >= '@' && s[i] <= '~')) ++i;
                continue;
            }
            if (s[i + 1] == ']') {
                i += 2;
                while (i < s.size() && s[i] != '\x07') {
                    if (s[i] == '\x1b' && i + 1 < s.size() && s[i + 1] == '\\') {
                        ++i;
                        break;
                    }
                    ++i;
                }
                continue;
            }
        }
        if (s[i] != '\r') out.push_back(s[i]);
    }
    return out;
}

std::optional<std::string> parse_pinggy_tcp_addr(const std::string& line) {
    size_t pos = line.find("tcp://");
    if (pos == std::string::npos) return std::nullopt;
    pos += 6;
    size_t end = pos;
    while (end < line.size()) {
        unsigned char c = (unsigned char)line[end];
        if (std::isalnum(c) || c == '.' || c == '-' || c == '_' || c == ':') {
            ++end;
        } else {
            break;
        }
    }
    if (end <= pos) return std::nullopt;
    std::string candidate = line.substr(pos, end - pos);
    size_t colon = candidate.rfind(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 >= candidate.size()) return std::nullopt;
    for (size_t i = colon + 1; i < candidate.size(); ++i) {
        if (!std::isdigit((unsigned char)candidate[i])) return std::nullopt;
    }
    return candidate;
}

std::optional<std::string> parse_playit_claim_url(const std::string& line) {
    static const std::regex re(R"(https://playit\.gg/claim/[A-Za-z0-9_-]+)");
    std::smatch m;
    if (std::regex_search(line, m, re)) return m.str(0);
    return std::nullopt;
}

std::optional<std::string> parse_playit_public_addr(const std::string& line) {
    // Match static Playit domains like example.gl.joinmc.link, example.joinmc.link, example.at.ply.gg:12345
    static const std::regex re(R"(([A-Za-z0-9-]+\.(?:[A-Za-z0-9-]+\.)?(?:joinmc\.link|ply\.gg)(?::[0-9]{2,5})?))");
    std::smatch m;
    if (std::regex_search(line, m, re)) return m.str(1);
    return std::nullopt;
}

std::string find_ssh_binary(const char* name) {
#ifdef _WIN32
    fs::path sys_bin = fs::path("C:\\Windows\\System32\\OpenSSH") / (std::string(name) + ".exe");
    std::error_code ec;
    if (fs::exists(sys_bin, ec)) return sys_bin.string();
#endif
    return name;
}

bool ensure_tunnel_ssh_key(fs::path& key_path_out, std::string& error_out) {
    std::error_code ec;
    fs::path dir = plat::user_data_dir() / "Tarn";
    fs::create_directories(dir, ec);
    if (ec) {
        dir = fs::temp_directory_path(ec);
    }
    key_path_out = dir / "tunnel_ed25519";
    if (fs::exists(key_path_out, ec)) {
        return true;
    }

    std::string keygen = find_ssh_binary("ssh-keygen");
    auto res = plat::run_process_capture(keygen, {"-t", "ed25519", "-N", "", "-f", key_path_out.string(), "-q"});
    if (!fs::exists(key_path_out, ec)) {
        error_out = "Could not generate SSH key via ssh-keygen (exit " + std::to_string(res.exit_code) + ")";
        if (!res.stderr_str.empty()) error_out += ": " + trim_copy(res.stderr_str);
        return false;
    }
#ifndef _WIN32
    ::chmod(key_path_out.c_str(), 0600);
#endif
    return true;
}

bool ensure_playit_binary(
    const fs::path& data_dir,
    fs::path& bin_out,
    const std::function<void(const std::string&)>& log_cb,
    std::string& error_out
) {
    std::error_code ec;
    fs::path tools_dir = (data_dir.empty() ? (plat::user_data_dir() / "Tarn") : data_dir) / "tools";
    fs::create_directories(tools_dir, ec);

#if defined(__APPLE__)
    (void)tools_dir;
    (void)log_cb;
    for (const char* cand : {"/opt/homebrew/bin/playit", "/usr/local/bin/playit"}) {
        if (fs::exists(cand, ec)) {
            bin_out = fs::path(cand);
            return true;
        }
    }
    auto chk = plat::run_process_capture("which", {"playit"});
    if (chk.exit_code == 0 && !trim_copy(chk.stdout_str).empty()) {
        bin_out = trim_copy(chk.stdout_str);
        return true;
    }
    error_out = "Install playit on macOS via `brew install playit` or from https://playit.gg/download";
    return false;
#else
#ifdef _WIN32
    bin_out = tools_dir / "playit.exe";
    const std::string dl_url = "https://github.com/playit-cloud/playit-agent/releases/latest/download/playit-windows-x86_64-signed.exe";
#else
    bin_out = tools_dir / "playit";
#if defined(__aarch64__) || defined(_M_ARM64)
    const std::string dl_url = "https://github.com/playit-cloud/playit-agent/releases/latest/download/playit-linux-aarch64";
#else
    const std::string dl_url = "https://github.com/playit-cloud/playit-agent/releases/latest/download/playit-linux-amd64";
#endif
#endif

    if (fs::exists(bin_out, ec) && fs::file_size(bin_out, ec) > 1024 * 100) {
        return true;
    }

    if (log_cb) log_cb("[Public Tunnel] Downloading official Playit.gg agent (one-time)...");
    uint64_t last_pct = 0;
    bool ok = plat::http_download_file(dl_url, bin_out, error_out, [&](uint64_t got, uint64_t total) {
        if (total > 0 && log_cb) {
            uint64_t pct = (got * 100) / total;
            if (pct >= last_pct + 25) {
                last_pct = pct;
                log_cb("[Public Tunnel] Downloading Playit.gg agent: " + std::to_string(pct) + "%");
            }
        }
    });
    if (!ok) {
        fs::remove(bin_out, ec);
        return false;
    }
#ifndef _WIN32
    ::chmod(bin_out.c_str(), 0755);
#endif
    return true;
#endif
}

std::string resolve_pinggy_dest(const std::string& raw_target) {
    std::string t = trim_copy(raw_target);
    if (t.empty() || t == "free.pinggy.io" || t == "tcp@free.pinggy.io") {
        return "tcp@free.pinggy.io";
    }
    if (t.find('@') != std::string::npos) {
        return t;
    }
    if (t.find('.') != std::string::npos) {
        return "tcp@" + t;
    }
    return t + "+tcp@a.pinggy.io";
}

void split_host_port(const std::string& input, std::string& host_out, std::string& port_out) {
    std::string t = trim_copy(input);
    if (t.empty()) {
        host_out = "bore.pub";
        port_out = BORE_DEFAULT_PORT;
        return;
    }
    size_t colon = t.rfind(':');
    if (colon != std::string::npos && t.find(':') == colon && colon > 0 && colon + 1 < t.size()) {
        bool all_digits = true;
        for (size_t i = colon + 1; i < t.size(); ++i) {
            if (!std::isdigit((unsigned char)t[i])) { all_digits = false; break; }
        }
        if (all_digits) {
            host_out = t.substr(0, colon);
            port_out = t.substr(colon + 1);
            return;
        }
    }
    host_out = t;
    port_out = BORE_DEFAULT_PORT;
}

bool set_nonblocking(sock_t s, bool nb) {
#ifdef _WIN32
    u_long mode = nb ? 1UL : 0UL;
    return ioctlsocket(s, FIONBIO, &mode) == 0;
#else
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) return false;
    return fcntl(s, F_SETFL, nb ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK)) == 0;
#endif
}

int last_sock_err() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

sock_t tcp_connect(
    const std::string& host,
    const std::string& port,
    int timeout_ms,
    const std::atomic<bool>* cancel_flag,
    std::string& error_out
) {
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    int gai_rc = getaddrinfo(host.c_str(), port.c_str(), &hints, &res);
    if (gai_rc != 0 || !res) {
        error_out = "DNS lookup failed for '" + host + "'";
#ifdef _WIN32
        error_out += " (WSA error " + std::to_string(gai_rc) + ")";
#else
        error_out += " (" + std::string(gai_strerror(gai_rc)) + ")";
#endif
        return INVALID_SOCK;
    }

    sock_t s = INVALID_SOCK;
    int last_err = 0;
    bool timed_out = false;
    bool cancelled = false;

    for (addrinfo* p = res; p; p = p->ai_next) {
        if (cancel_flag && !cancel_flag->load()) {
            cancelled = true;
            break;
        }
        s = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (s == INVALID_SOCK) {
            last_err = last_sock_err();
            continue;
        }

        set_nonblocking(s, true);
        int rc = connect(s, p->ai_addr, (int)p->ai_addrlen);
        if (rc == 0) {
            set_nonblocking(s, false);
            break;
        }

        int err = last_sock_err();
#ifdef _WIN32
        bool in_progress = (err == WSAEWOULDBLOCK || err == WSAEINPROGRESS);
#else
        bool in_progress = (err == EINPROGRESS || err == EWOULDBLOCK);
#endif
        if (!in_progress) {
            last_err = err;
            close_sock(s);
            s = INVALID_SOCK;
            continue;
        }

        bool connected = false;
        int waited = 0;
        while (waited < timeout_ms) {
            if (cancel_flag && !cancel_flag->load()) {
                cancelled = true;
                break;
            }
            int step = (std::min)(250, timeout_ms - waited);
            fd_set wfds, efds;
            FD_ZERO(&wfds);
            FD_ZERO(&efds);
            FD_SET(s, &wfds);
            FD_SET(s, &efds);
            timeval tv{};
            tv.tv_sec = step / 1000;
            tv.tv_usec = (step % 1000) * 1000;
            int sel = select((int)s + 1, nullptr, &wfds, &efds, &tv);
            if (sel > 0) {
                int so_err = 0;
                socklen_t len = sizeof(so_err);
                getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&so_err, &len);
                if (so_err == 0 && FD_ISSET(s, &wfds)) {
                    connected = true;
                } else {
                    last_err = so_err ? so_err : last_sock_err();
                }
                break;
            } else if (sel < 0) {
                last_err = last_sock_err();
                break;
            }
            waited += step;
        }

        if (connected) {
            set_nonblocking(s, false);
            break;
        }
        if (waited >= timeout_ms && !cancelled && last_err == 0) {
            timed_out = true;
        }
        close_sock(s);
        s = INVALID_SOCK;
        if (cancelled) break;
    }

    freeaddrinfo(res);
    if (s == INVALID_SOCK) {
        if (cancelled) {
            error_out = "Connection cancelled.";
        } else if (timed_out) {
            error_out = "Timed out connecting to " + host + ":" + port + ".";
        } else {
            error_out = "Could not connect to " + host + ":" + port + " (socket error " + std::to_string(last_err) + ").";
        }
    }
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

void handle_forwarded_connection(std::string relay_host, std::string relay_port, std::string conn_uuid, uint16_t local_port) {
    std::string err;
    sock_t remote = tcp_connect(relay_host, relay_port, 8000, nullptr, err);
    if (remote == INVALID_SOCK) return;
    if (!send_bore_frame(remote, json{{"Accept", conn_uuid}})) {
        close_sock(remote);
        return;
    }
    sock_t local = tcp_connect("127.0.0.1", std::to_string(local_port), 4000, nullptr, err);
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

void PublicTunnel::start(
    uint16_t local_port,
    const std::string& provider,
    const std::string& target,
    const fs::path& data_dir,
    EventCallback cb
) {
    stop();

    std::string mode = "playit";
    if (provider == "pinggy") mode = "pinggy";
    else if (provider == "bore") mode = "bore";

    {
        std::lock_guard<std::mutex> lk(mu_);
        local_port_ = local_port;
        provider_ = mode;
        public_address_ = std::nullopt;
        claim_url_ = std::nullopt;
    }
    running_.store(true);

    worker_ = std::thread([this, local_port, mode, target, data_dir, cb]() {
        auto emit = [&](const std::string& line) {
            if (cb) cb(status(), line);
        };

        if (mode == "playit") {
            std::string saved_static_addr = trim_copy(target);
            emit("[Public Tunnel] Starting Playit.gg static-IP agent (for local port " + std::to_string(local_port) + ")...");

            fs::path playit_bin;
            std::string bin_err;
            if (!ensure_playit_binary(data_dir, playit_bin, emit, bin_err)) {
                running_.store(false);
                emit("[Public Tunnel] Failed preparing Playit.gg agent: " + bin_err);
                return;
            }
            if (!running_.load()) {
                emit("[Public Tunnel] Tunnel cancelled.");
                return;
            }

            struct ExitState {
                std::mutex m;
                std::condition_variable cv;
                bool done = false;
                int code = 0;
                std::atomic<bool> got_addr{false};
                std::atomic<bool> got_claim{false};
            };
            auto exit_state = std::make_shared<ExitState>();
            auto proc = std::make_shared<plat::ManagedProcess>();
            {
                std::lock_guard<std::mutex> lk(mu_);
                child_proc_ = proc;
            }

            std::string start_err;
            bool ok = proc->start(
                playit_bin.string(),
                {"--stdout"},
                playit_bin.parent_path(),
                [this, cb, exit_state, saved_static_addr](const std::string& /*stream*/, const std::string& raw_line) {
                    auto send_line = [&](const std::string& l) {
                        if (cb) cb(status(), l);
                    };
                    std::string line = trim_copy(strip_ansi(raw_line));
                    if (line.empty()) return;

                    if (auto claim = parse_playit_claim_url(line)) {
                        if (!exit_state->got_claim.exchange(true)) {
                            {
                                std::lock_guard<std::mutex> lk(mu_);
                                claim_url_ = *claim;
                            }
                            send_line("[Playit.gg] 1-time setup: open " + *claim + " to link your free permanent Minecraft IP!");
                        }
                        return;
                    }

                    if (auto addr = parse_playit_public_addr(line)) {
                        if (!exit_state->got_addr.exchange(true)) {
                            {
                                std::lock_guard<std::mutex> lk(mu_);
                                public_address_ = *addr;
                                claim_url_ = std::nullopt;
                            }
                            send_line("[Playit.gg] Live! Permanent static IP: " + *addr);
                        }
                        return;
                    }

                    // If already claimed & running, Playit may log tunnel connected / secret loaded without echoing domain
                    if ((line.find("tunnel running") != std::string::npos ||
                         line.find("Connected to") != std::string::npos ||
                         line.find("agent_registered") != std::string::npos ||
                         line.find("registered") != std::string::npos) &&
                        !exit_state->got_addr.load() && !saved_static_addr.empty()) {
                        if (!exit_state->got_addr.exchange(true)) {
                            {
                                std::lock_guard<std::mutex> lk(mu_);
                                public_address_ = saved_static_addr;
                                claim_url_ = std::nullopt;
                            }
                            send_line("[Playit.gg] Live! Permanent static IP: " + saved_static_addr);
                        }
                    }

                    send_line("[Playit.gg] " + line);
                },
                [exit_state](int code) {
                    std::lock_guard<std::mutex> lk(exit_state->m);
                    exit_state->code = code;
                    exit_state->done = true;
                    exit_state->cv.notify_all();
                },
                start_err,
                true
            );

            if (!ok) {
                {
                    std::lock_guard<std::mutex> lk(mu_);
                    child_proc_.reset();
                }
                running_.store(false);
                emit("[Public Tunnel] Failed launching Playit.gg (" + start_err + ").");
                return;
            }

            {
                std::unique_lock<std::mutex> lk(exit_state->m);
                exit_state->cv.wait(lk, [&]() { return exit_state->done; });
            }

            {
                std::lock_guard<std::mutex> lk(mu_);
                child_proc_.reset();
            }
            proc.reset();

            {
                std::lock_guard<std::mutex> lk(mu_);
                public_address_ = std::nullopt;
                claim_url_ = std::nullopt;
            }
            running_.store(false);
            emit("[Public Tunnel] Playit.gg tunnel stopped.");
            return;
        }

        if (mode == "pinggy") {
            std::string ssh_dest = resolve_pinggy_dest(target);
            emit("[Public Tunnel] Connecting via Pinggy (" + ssh_dest + ", forwarding local port " + std::to_string(local_port) + ")...");

            fs::path key_path;
            std::string key_err;
            if (!ensure_tunnel_ssh_key(key_path, key_err)) {
                running_.store(false);
                emit("[Public Tunnel] Failed preparing OpenSSH key: " + key_err + ". Make sure OpenSSH Client is installed.");
                return;
            }
            if (!running_.load()) {
                emit("[Public Tunnel] Tunnel cancelled.");
                return;
            }

            std::string ssh_bin = find_ssh_binary("ssh");
            std::vector<std::string> args = {
                "-p", "443",
                "-i", key_path.string(),
                "-o", "IdentitiesOnly=yes",
                "-o", "StrictHostKeyChecking=no",
#ifdef _WIN32
                "-o", "UserKnownHostsFile=NUL",
#else
                "-o", "UserKnownHostsFile=/dev/null",
#endif
                "-o", "BatchMode=yes",
                "-o", "ServerAliveInterval=30",
                "-o", "ServerAliveCountMax=3",
                "-o", "ConnectTimeout=10",
                "-o", "ExitOnForwardFailure=yes",
                "-T",
                "-R", "0:127.0.0.1:" + std::to_string(local_port),
                ssh_dest
            };

            struct ExitState {
                std::mutex m;
                std::condition_variable cv;
                bool done = false;
                int code = 0;
                std::atomic<bool> got_addr{false};
            };
            auto exit_state = std::make_shared<ExitState>();
            auto proc = std::make_shared<plat::ManagedProcess>();

            {
                std::lock_guard<std::mutex> lk(mu_);
                child_proc_ = proc;
            }

            std::string start_err;
            bool ok = proc->start(
                ssh_bin,
                args,
                {},
                [this, cb, exit_state](const std::string& stream, const std::string& raw_line) {
                    auto send_line = [&](const std::string& l) {
                        if (cb) cb(status(), l);
                    };
                    std::string line = trim_copy(strip_ansi(raw_line));
                    if (line.empty()) return;
                    if (line.rfind("Warning: Permanently added", 0) == 0) return;

                    if (auto addr = parse_pinggy_tcp_addr(line)) {
                        if (!exit_state->got_addr.exchange(true)) {
                            {
                                std::lock_guard<std::mutex> lk(mu_);
                                public_address_ = *addr;
                            }
                            send_line("[Public Tunnel] Live! Friends can join at: " + *addr);
                        }
                        return;
                    }

                    if (line.find("You are not authenticated.") != std::string::npos) return;
                    if (line.find("Your tunnel will expire") != std::string::npos) {
                        send_line("[Public Tunnel] Free Pinggy session lasts 60 minutes (use Playit.gg for a permanent static IP).");
                        return;
                    }
                    if (stream == "stderr" && line.find("Allocated port") != std::string::npos) return;
                    if (stream == "stderr" || line.find("Error") != std::string::npos || line.find("error") != std::string::npos) {
                        send_line("[Public Tunnel] " + line);
                    }
                },
                [exit_state](int code) {
                    std::lock_guard<std::mutex> lk(exit_state->m);
                    exit_state->code = code;
                    exit_state->done = true;
                    exit_state->cv.notify_all();
                },
                start_err,
                true
            );

            if (!ok) {
                {
                    std::lock_guard<std::mutex> lk(mu_);
                    child_proc_.reset();
                }
                running_.store(false);
                emit("[Public Tunnel] Failed launching OpenSSH (" + start_err + ").");
                return;
            }

            {
                std::unique_lock<std::mutex> lk(exit_state->m);
                exit_state->cv.wait(lk, [&]() { return exit_state->done; });
            }

            {
                std::lock_guard<std::mutex> lk(mu_);
                child_proc_.reset();
            }
            proc.reset();

            bool was_stopping = !running_.load();
            {
                std::lock_guard<std::mutex> lk(mu_);
                public_address_ = std::nullopt;
            }
            running_.store(false);

            if (!was_stopping && !exit_state->got_addr.load()) {
                emit("[Public Tunnel] Pinggy tunnel disconnected before going live (exit " + std::to_string(exit_state->code) + "). Check your internet or firewall.");
            } else {
                emit("[Public Tunnel] Tunnel closed.");
            }
            return;
        }

        // Native C++20 Bore protocol mode (custom self-hosted `bore server` or public relay)
        std::string host, port;
        split_host_port(target, host, port);
        emit("[Public Tunnel] Connecting to bore relay " + host + ":" + port + " (forwarding local port " + std::to_string(local_port) + ")...");

        std::string conn_err;
        sock_t ctrl = tcp_connect(host, port, 8000, &running_, conn_err);
        if (ctrl == INVALID_SOCK) {
            running_.store(false);
            std::string msg = "[Public Tunnel] " + conn_err;
            if (host == "bore.pub") {
                msg += " Note: bore.pub is often offline — switch provider to Playit.gg (Static IP) or Pinggy (Instant Free).";
            }
            emit(msg);
            return;
        }
        {
            std::lock_guard<std::mutex> lk(mu_);
            ctrl_sock_ = (intptr_t)ctrl;
        }

        if (!send_bore_frame(ctrl, json{{"Hello", 0}})) {
            close_sock(ctrl);
            {
                std::lock_guard<std::mutex> lk(mu_);
                ctrl_sock_ = -1;
            }
            running_.store(false);
            emit("[Public Tunnel] Failed sending handshake.");
            return;
        }

        std::string rx_buf;
        json frame;
        if (!recv_bore_frame(ctrl, rx_buf, frame)) {
            close_sock(ctrl);
            {
                std::lock_guard<std::mutex> lk(mu_);
                ctrl_sock_ = -1;
            }
            running_.store(false);
            emit("[Public Tunnel] Relay closed connection during handshake.");
            return;
        }

        if (frame.is_object() && frame.contains("Error")) {
            close_sock(ctrl);
            {
                std::lock_guard<std::mutex> lk(mu_);
                ctrl_sock_ = -1;
            }
            running_.store(false);
            emit("[Public Tunnel] Relay error: " + frame["Error"].get<std::string>());
            return;
        }

        if (!frame.is_object() || !frame.contains("Hello")) {
            close_sock(ctrl);
            {
                std::lock_guard<std::mutex> lk(mu_);
                ctrl_sock_ = -1;
            }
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
                std::thread(handle_forwarded_connection, host, port, cid, local_port).detach();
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
    std::shared_ptr<plat::ManagedProcess> proc;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (ctrl_sock_ != -1) {
            close_sock((sock_t)ctrl_sock_);
            ctrl_sock_ = -1;
        }
        proc = child_proc_;
        public_address_ = std::nullopt;
        claim_url_ = std::nullopt;
    }
    if (proc) {
        proc->kill();
        proc.reset();
    }
    if (worker_.joinable()) {
        worker_.join();
    }
}

TunnelStatus PublicTunnel::status() const {
    std::lock_guard<std::mutex> lk(mu_);
    return TunnelStatus{running_.load(), local_port_, provider_, public_address_, claim_url_};
}

} // namespace tarn
