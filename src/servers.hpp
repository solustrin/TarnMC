#pragma once

#include "models.hpp"
#include "platform.hpp"
#include "storage.hpp"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace tarn::servers {

std::vector<std::string> fetch_versions(const LauncherPaths& paths, const std::string& software);

std::shared_ptr<plat::ManagedProcess> start_server(
    const LauncherPaths& paths,
    const ServerProfile& server,
    const LauncherSettings& settings,
    std::function<void(const std::string& stream, const std::string& line)> on_log,
    std::function<void(int exit_code)> on_exit
);

// Server mods / plugins management (isolated per-server from client mod library)
std::vector<InstalledMod> list_server_mods(const LauncherPaths& paths, const std::string& server_id, const std::string& software);
std::vector<std::string> import_local_server_jars(const LauncherPaths& paths, const std::string& server_id, const std::string& software);
std::string toggle_server_mod(const LauncherPaths& paths, const std::string& server_id, const std::string& software, const std::string& filename);
void delete_server_mod(const LauncherPaths& paths, const std::string& server_id, const std::string& software, const std::string& filename);
std::vector<std::string> list_known_players(const LauncherPaths& paths, const std::string& server_id);

} // namespace tarn::servers
