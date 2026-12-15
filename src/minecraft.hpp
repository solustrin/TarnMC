#pragma once

#include "models.hpp"
#include "platform.hpp"
#include "storage.hpp"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace tarn::mc {

struct VersionSummary {
    std::string id;
    std::string type;
    std::string release_time;
};

inline void to_json(json& j, const VersionSummary& v) {
    j = json{{"id", v.id}, {"type", v.type}, {"release_time", v.release_time}};
}

std::vector<VersionSummary> fetch_versions(const LauncherPaths& paths, bool include_snapshots);

struct LaunchCallbacks {
    std::function<void(const std::string& stage, const std::string& msg, float pct)> on_progress;
    std::function<void(const std::string& stream, const std::string& line)> on_log;
    std::function<void(int exit_code, uint64_t playtime_secs)> on_exit;
    std::function<void(const std::string& filename)> on_screenshot_copied;
};

std::shared_ptr<plat::ManagedProcess> launch_instance(
    const LauncherPaths& paths,
    const Instance& instance,
    const Account& account,
    const LauncherSettings& settings,
    const LaunchCallbacks& cb
);

} // namespace tarn::mc
