#pragma once

#include "models.hpp"
#include <filesystem>
#include <string>

namespace tarn {

namespace fs = std::filesystem;

struct LauncherPaths {
    fs::path root;
    bool is_portable = true;
    fs::path state_file;
    fs::path meta_dir;
    fs::path assets_dir;
    fs::path libraries_dir;
    fs::path versions_dir;
    fs::path runtimes_dir;
    fs::path instances_dir;
    fs::path mod_library_dir;
    fs::path servers_dir;
    fs::path fonts_dir;
    fs::path media_dir;
    fs::path authlib_dir;
    fs::path skins_dir;

    static LauncherPaths init();

    fs::path instance_root(const std::string& id) const { return instances_dir / id; }
    fs::path instance_mc_dir(const std::string& id) const { return instance_root(id) / ".minecraft"; }
    fs::path instance_natives_dir(const std::string& id) const { return instance_root(id) / "natives"; }
    fs::path server_dir(const std::string& id) const { return servers_dir / id; }

    fs::path ensure_instance_dirs(const std::string& id) const;
    AppStateData load_state() const;
    void save_state(const AppStateData& data) const;

    std::string font_data_uri(const CustomFontEntry& entry) const;
    std::string media_data_uri(const std::string& filename) const;
    std::string skin_data_uri(const std::string& filename) const;
};

void link_or_copy(const fs::path& src, const fs::path& dst);
std::string sanitize_filename(const std::string& name);

} // namespace tarn
