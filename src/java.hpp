#pragma once

#include "models.hpp"
#include "storage.hpp"
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace tarn::java {

std::vector<JavaInstallation> detect_installations(const fs::path* runtimes_dir);
std::optional<JavaInstallation> probe_java(const fs::path& exe_path, bool portable);
bool is_compatible(uint32_t installed_major, uint32_t required_major);
uint32_t recommended_major(const std::string& mc_version);

std::string ensure_java_for_version(
    const LauncherPaths& paths,
    uint32_t required_major,
    const std::optional<std::string>& explicit_override,
    bool auto_download,
    const std::function<void(const std::string& msg, float pct)>& on_progress
);

} // namespace tarn::java
