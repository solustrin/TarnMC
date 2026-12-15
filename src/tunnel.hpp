#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace tarn {

struct TunnelStatus {
    bool running = false;
    uint16_t local_port = 25565;
    std::optional<std::string> public_address;
};

/// Native C++20 Public Address TCP Tunnel implementing the open-source `bore.pub` protocol.
/// Zero external binary, zero account signup, 1-click public IP (`bore.pub:<port>`).
class PublicTunnel {
public:
    using EventCallback = std::function<void(const TunnelStatus& status, const std::string& log_line)>;

    PublicTunnel() = default;
    ~PublicTunnel() { stop(); }

    void start(uint16_t local_port, const std::string& relay_host, EventCallback cb);
    void stop();
    TunnelStatus status() const;

private:
    mutable std::mutex mu_;
    std::atomic<bool> running_{false};
    uint16_t local_port_ = 25565;
    std::optional<std::string> public_address_;
    intptr_t ctrl_sock_ = -1;
    std::thread worker_;
};

} // namespace tarn
