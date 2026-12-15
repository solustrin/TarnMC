#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace tarn {

namespace plat {
class ManagedProcess;
}

struct TunnelStatus {
    bool running = false;
    uint16_t local_port = 25565;
    std::string provider = "playit";
    std::optional<std::string> public_address;
    std::optional<std::string> claim_url;
};

/// Built-in Public Address TCP Tunnel supporting:
/// - "playit": Playit.gg agent (auto-downloaded, 1-time free claim, permanent static IP that never changes)
/// - "pinggy": Instant zero-account free TCP tunnel via OS built-in OpenSSH (`tcp@free.pinggy.io`, 60 min sessions)
/// - "bore": Native C++20 `bore` TCP relay protocol (for self-hosted `bore server`)
class PublicTunnel {
public:
    using EventCallback = std::function<void(const TunnelStatus& status, const std::string& log_line)>;

    PublicTunnel() = default;
    ~PublicTunnel() { stop(); }

    void start(
        uint16_t local_port,
        const std::string& provider,
        const std::string& target,
        const std::filesystem::path& data_dir,
        EventCallback cb
    );
    void stop();
    TunnelStatus status() const;

private:
    mutable std::mutex mu_;
    std::atomic<bool> running_{false};
    uint16_t local_port_ = 25565;
    std::string provider_ = "playit";
    std::optional<std::string> public_address_;
    std::optional<std::string> claim_url_;
    intptr_t ctrl_sock_ = -1;
    std::shared_ptr<plat::ManagedProcess> child_proc_;
    std::thread worker_;
};

} // namespace tarn
