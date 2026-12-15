#pragma once

#include "models.hpp"
#include "storage.hpp"
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tarn::modrinth {

json search(
    const std::string& query,
    const std::string& project_type,
    const std::optional<std::string>& mc_version,
    const std::optional<std::string>& loader,
    const std::string& index,
    uint32_t offset,
    uint32_t limit
);

json search_server(
    const std::string& query,
    const std::string& software,
    const std::optional<std::string>& mc_version,
    const std::string& index,
    uint32_t offset,
    uint32_t limit
);

json install_server_mod_with_dependencies(
    const LauncherPaths& paths,
    const std::string& server_id,
    const std::string& software,
    const std::string& project_id,
    const std::string& project_title,
    const std::optional<std::string>& mc_version
);

json get_project_versions(
    const std::string& project_id,
    const std::optional<std::string>& mc_version,
    const std::optional<std::string>& loader
);

std::pair<std::vector<SharedMod>, std::vector<std::string>> download_mod_with_dependencies(
    const LauncherPaths& paths,
    const std::string& project_id,
    const std::string& project_title,
    const std::optional<std::string>& mc_version,
    const std::optional<std::string>& loader,
    const std::optional<std::string>& apply_instance_id
);

std::string install_asset_file(
    const LauncherPaths& paths,
    const std::string& instance_id,
    const std::string& project_type,
    const std::string& download_url,
    const std::string& filename
);

Instance install_modpack(
    const LauncherPaths& paths,
    const std::string& pack_title,
    const std::string& mrpack_url
);

std::vector<SharedMod> import_local_jars(
    const LauncherPaths& paths,
    const std::optional<std::string>& apply_instance_id
);

void apply_shared_mod(const LauncherPaths& paths, const std::string& instance_id, const std::string& filename);
void remove_shared_mod(const LauncherPaths& paths, const std::string& instance_id, const std::string& filename);

std::vector<InstalledMod> list_instance_mods(const LauncherPaths& paths, const std::string& instance_id);
std::string toggle_instance_mod(const LauncherPaths& paths, const std::string& instance_id, const std::string& filename);
void delete_instance_mod(const LauncherPaths& paths, const std::string& instance_id, const std::string& filename);

void inspect_jar_loaders(const fs::path& jar, const std::string& fallback_fn, std::string& title_out, std::vector<std::string>& loaders_out);

} // namespace tarn::modrinth
