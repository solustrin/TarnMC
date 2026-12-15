#pragma once

#include "models.hpp"
#include "storage.hpp"
#include <optional>
#include <string>
#include <vector>

namespace tarn::loaders {

struct LoaderVersionOption {
    std::string version;
    bool stable = false;
};

inline void to_json(json& j, const LoaderVersionOption& o) {
    j = json{{"version", o.version}, {"stable", o.stable}};
}

std::vector<LoaderVersionOption> fetch_versions(const std::string& loader, const std::string& mc_version);

std::optional<json> resolve_profile(
    const LauncherPaths& paths,
    const std::string& java_path,
    const std::string& loader,
    const std::string& mc_version,
    const std::optional<std::string>& loader_version
);

} // namespace tarn::loaders
