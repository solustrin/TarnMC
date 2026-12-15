#pragma once

#include "../third_party/json.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tarn {

using json = nlohmann::json;

struct Instance {
    std::string id;
    std::string name;
    std::string mc_version;
    std::string loader = "fabric"; // fabric | neoforge | forge | quilt (legacy: vanilla)
    std::optional<std::string> loader_version;
    std::string icon = "block";
    std::string group;
    std::optional<uint32_t> memory_mb;
    std::optional<std::string> java_path;
    std::optional<std::string> jvm_args;
    uint64_t playtime_secs = 0;
    std::optional<std::string> last_played;
    std::string created_at;
    std::string notes;
};

struct SharedMod {
    std::string id;
    std::string filename;
    std::string title;
    std::optional<std::string> project_id;
    std::optional<std::string> version_number;
    std::vector<std::string> mc_versions;
    std::vector<std::string> loaders;
    std::string source = "modrinth"; // modrinth | local
    uint64_t size_bytes = 0;
    std::string added_at;
};

struct ServerProfile {
    std::string id;
    std::string name;
    std::string software = "paper"; // paper | fabric | purpur
    std::string mc_version;
    uint32_t memory_mb = 2048;
    uint16_t port = 25565;
    uint32_t max_players = 20;
    std::string motd = "Minecraft Server hosted with Tarn";
    bool online_mode = false;
    bool eula_accepted = true;
    std::string created_at;
};

struct Account {
    std::string id;
    std::string kind = "offline"; // offline | elyby | authlib | microsoft
    std::string username;
    std::string uuid;
    std::optional<std::string> access_token;
    std::optional<std::string> refresh_token;
    std::optional<std::string> auth_server_url;
    std::optional<int64_t> expires_at;
    std::optional<std::string> skin_file;
    std::string skin_model = "classic"; // classic | slim
    std::optional<std::string> skin_url;
};

struct CustomFontEntry {
    std::string id;
    std::string name;
    std::string filename;
    std::string format;
};

struct LauncherSettings {
    std::string ui_style = "native";
    std::string theme_preset = "graphite";
    std::string accent_color = "#3fb950";
    std::string font_family = "Inter";
    float font_scale = 1.0f;
    uint32_t surface_blur = 14;
    uint32_t card_radius = 10;
    std::string animation_speed = "normal";
    std::string ambience = "none";
    std::optional<std::string> sidebar_media;
    std::optional<std::string> background_image;
    float background_opacity = 0.22f;
    uint32_t background_blur = 6;
    uint32_t default_memory_mb = 4096;
    std::optional<std::string> default_java_path;
    bool auto_download_java = true;
    std::string default_jvm_args =
        "-XX:+UseG1GC -XX:+UnlockExperimentalVMOptions -XX:G1NewSizePercent=20 "
        "-XX:G1ReservePercent=20 -XX:MaxGCPauseMillis=50 -XX:G1HeapRegionSize=32M";
    bool auto_copy_screenshots = true;
    bool close_on_launch = false;
    bool hide_authlib_server_name = true;
    std::optional<std::string> msa_client_id;
    std::optional<std::string> playit_static_ip;
    std::vector<CustomFontEntry> custom_fonts;
};

struct AppStateData {
    std::vector<Instance> instances;
    std::vector<SharedMod> shared_mods;
    std::vector<ServerProfile> servers;
    std::vector<Account> accounts;
    std::optional<std::string> active_account_id;
    LauncherSettings settings;
};

struct JavaInstallation {
    std::string path;
    std::string version;
    uint32_t major = 0;
    std::string vendor;
    bool portable = false;
};

struct InstalledMod {
    std::string filename;
    bool enabled = true;
    uint64_t size_bytes = 0;
    bool is_shared = false;
    std::vector<std::string> loaders;
    std::string mod_name;
};

// ---------- JSON Helpers ----------

template <typename T>
inline void put_opt(json& j, const char* key, const std::optional<T>& opt) {
    if (opt.has_value()) j[key] = *opt;
    else j[key] = nullptr;
}

template <typename T>
inline std::optional<T> get_opt(const json& j, const char* key) {
    if (j.contains(key) && !j[key].is_null()) {
        try { return j[key].get<T>(); } catch (...) {}
    }
    return std::nullopt;
}

template <typename T>
inline T get_or(const json& j, const char* key, T def) {
    if (j.contains(key) && !j[key].is_null()) {
        try { return j[key].get<T>(); } catch (...) {}
    }
    return def;
}

inline void to_json(json& j, const CustomFontEntry& f) {
    j = json{{"id", f.id}, {"name", f.name}, {"filename", f.filename}, {"format", f.format}};
}
inline void from_json(const json& j, CustomFontEntry& f) {
    f.id = get_or<std::string>(j, "id", "");
    f.name = get_or<std::string>(j, "name", "");
    f.filename = get_or<std::string>(j, "filename", "");
    f.format = get_or<std::string>(j, "format", "truetype");
}

inline void to_json(json& j, const Instance& i) {
    j = json{
        {"id", i.id}, {"name", i.name}, {"mc_version", i.mc_version},
        {"loader", i.loader}, {"icon", i.icon}, {"group", i.group},
        {"playtime_secs", i.playtime_secs}, {"created_at", i.created_at}, {"notes", i.notes}
    };
    put_opt(j, "loader_version", i.loader_version);
    put_opt(j, "memory_mb", i.memory_mb);
    put_opt(j, "java_path", i.java_path);
    put_opt(j, "jvm_args", i.jvm_args);
    put_opt(j, "last_played", i.last_played);
}
inline void from_json(const json& j, Instance& i) {
    i.id = get_or<std::string>(j, "id", "");
    i.name = get_or<std::string>(j, "name", "");
    i.mc_version = get_or<std::string>(j, "mc_version", "1.21.4");
    i.loader = get_or<std::string>(j, "loader", "fabric");
    i.loader_version = get_opt<std::string>(j, "loader_version");
    i.icon = get_or<std::string>(j, "icon", "block");
    i.group = get_or<std::string>(j, "group", "");
    i.memory_mb = get_opt<uint32_t>(j, "memory_mb");
    i.java_path = get_opt<std::string>(j, "java_path");
    i.jvm_args = get_opt<std::string>(j, "jvm_args");
    i.playtime_secs = get_or<uint64_t>(j, "playtime_secs", 0);
    i.last_played = get_opt<std::string>(j, "last_played");
    i.created_at = get_or<std::string>(j, "created_at", "");
    i.notes = get_or<std::string>(j, "notes", "");
}

inline void to_json(json& j, const SharedMod& m) {
    j = json{
        {"id", m.id}, {"filename", m.filename}, {"title", m.title},
        {"mc_versions", m.mc_versions}, {"loaders", m.loaders},
        {"source", m.source}, {"size_bytes", m.size_bytes}, {"added_at", m.added_at}
    };
    put_opt(j, "project_id", m.project_id);
    put_opt(j, "version_number", m.version_number);
}
inline void from_json(const json& j, SharedMod& m) {
    m.id = get_or<std::string>(j, "id", "");
    m.filename = get_or<std::string>(j, "filename", "");
    m.title = get_or<std::string>(j, "title", "");
    m.project_id = get_opt<std::string>(j, "project_id");
    m.version_number = get_opt<std::string>(j, "version_number");
    m.mc_versions = get_or<std::vector<std::string>>(j, "mc_versions", {});
    m.loaders = get_or<std::vector<std::string>>(j, "loaders", {});
    m.source = get_or<std::string>(j, "source", "modrinth");
    m.size_bytes = get_or<uint64_t>(j, "size_bytes", 0);
    m.added_at = get_or<std::string>(j, "added_at", "");
}

inline void to_json(json& j, const ServerProfile& s) {
    j = json{
        {"id", s.id}, {"name", s.name}, {"software", s.software},
        {"mc_version", s.mc_version}, {"memory_mb", s.memory_mb},
        {"port", s.port}, {"max_players", s.max_players},
        {"motd", s.motd}, {"online_mode", s.online_mode},
        {"eula_accepted", s.eula_accepted}, {"created_at", s.created_at}
    };
}
inline void from_json(const json& j, ServerProfile& s) {
    s.id = get_or<std::string>(j, "id", "");
    s.name = get_or<std::string>(j, "name", "");
    s.software = get_or<std::string>(j, "software", "paper");
    s.mc_version = get_or<std::string>(j, "mc_version", "1.21.4");
    s.memory_mb = get_or<uint32_t>(j, "memory_mb", 2048);
    s.port = get_or<uint16_t>(j, "port", 25565);
    s.max_players = get_or<uint32_t>(j, "max_players", 20);
    s.motd = get_or<std::string>(j, "motd", "Minecraft Server hosted with Tarn");
    s.online_mode = get_or<bool>(j, "online_mode", false);
    s.eula_accepted = get_or<bool>(j, "eula_accepted", true);
    s.created_at = get_or<std::string>(j, "created_at", "");
}

inline void to_json(json& j, const Account& a) {
    j = json{
        {"id", a.id}, {"kind", a.kind}, {"username", a.username},
        {"uuid", a.uuid}, {"skin_model", a.skin_model}
    };
    put_opt(j, "access_token", a.access_token);
    put_opt(j, "refresh_token", a.refresh_token);
    put_opt(j, "auth_server_url", a.auth_server_url);
    put_opt(j, "expires_at", a.expires_at);
    put_opt(j, "skin_file", a.skin_file);
    put_opt(j, "skin_url", a.skin_url);
}
inline void from_json(const json& j, Account& a) {
    a.id = get_or<std::string>(j, "id", "");
    a.kind = get_or<std::string>(j, "kind", "offline");
    a.username = get_or<std::string>(j, "username", "");
    a.uuid = get_or<std::string>(j, "uuid", "");
    a.access_token = get_opt<std::string>(j, "access_token");
    a.refresh_token = get_opt<std::string>(j, "refresh_token");
    a.auth_server_url = get_opt<std::string>(j, "auth_server_url");
    a.expires_at = get_opt<int64_t>(j, "expires_at");
    a.skin_file = get_opt<std::string>(j, "skin_file");
    a.skin_model = get_or<std::string>(j, "skin_model", "classic");
    a.skin_url = get_opt<std::string>(j, "skin_url");
}

inline void to_json(json& j, const LauncherSettings& s) {
    j = json{
        {"ui_style", s.ui_style}, {"theme_preset", s.theme_preset},
        {"accent_color", s.accent_color}, {"font_family", s.font_family},
        {"font_scale", s.font_scale}, {"surface_blur", s.surface_blur},
        {"card_radius", s.card_radius}, {"animation_speed", s.animation_speed},
        {"ambience", s.ambience}, {"background_opacity", s.background_opacity},
        {"background_blur", s.background_blur}, {"default_memory_mb", s.default_memory_mb},
        {"auto_download_java", s.auto_download_java}, {"default_jvm_args", s.default_jvm_args},
        {"auto_copy_screenshots", s.auto_copy_screenshots}, {"close_on_launch", s.close_on_launch},
        {"hide_authlib_server_name", s.hide_authlib_server_name}, {"custom_fonts", s.custom_fonts}
    };
    put_opt(j, "sidebar_media", s.sidebar_media);
    put_opt(j, "background_image", s.background_image);
    put_opt(j, "default_java_path", s.default_java_path);
    put_opt(j, "msa_client_id", s.msa_client_id);
    put_opt(j, "playit_static_ip", s.playit_static_ip);
}
inline void from_json(const json& j, LauncherSettings& s) {
    LauncherSettings d;
    s.ui_style = get_or<std::string>(j, "ui_style", d.ui_style);
    s.theme_preset = get_or<std::string>(j, "theme_preset", d.theme_preset);
    s.accent_color = get_or<std::string>(j, "accent_color", d.accent_color);
    s.font_family = get_or<std::string>(j, "font_family", d.font_family);
    s.font_scale = get_or<float>(j, "font_scale", d.font_scale);
    s.surface_blur = get_or<uint32_t>(j, "surface_blur", d.surface_blur);
    s.card_radius = get_or<uint32_t>(j, "card_radius", d.card_radius);
    s.animation_speed = get_or<std::string>(j, "animation_speed", d.animation_speed);
    s.ambience = get_or<std::string>(j, "ambience", d.ambience);
    s.sidebar_media = get_opt<std::string>(j, "sidebar_media");
    s.background_image = get_opt<std::string>(j, "background_image");
    s.background_opacity = get_or<float>(j, "background_opacity", d.background_opacity);
    s.background_blur = get_or<uint32_t>(j, "background_blur", d.background_blur);
    s.default_memory_mb = get_or<uint32_t>(j, "default_memory_mb", d.default_memory_mb);
    s.default_java_path = get_opt<std::string>(j, "default_java_path");
    s.auto_download_java = get_or<bool>(j, "auto_download_java", d.auto_download_java);
    s.default_jvm_args = get_or<std::string>(j, "default_jvm_args", d.default_jvm_args);
    s.auto_copy_screenshots = get_or<bool>(j, "auto_copy_screenshots", d.auto_copy_screenshots);
    s.close_on_launch = get_or<bool>(j, "close_on_launch", d.close_on_launch);
    s.hide_authlib_server_name = get_or<bool>(j, "hide_authlib_server_name", d.hide_authlib_server_name);
    s.msa_client_id = get_opt<std::string>(j, "msa_client_id");
    s.playit_static_ip = get_opt<std::string>(j, "playit_static_ip");
    s.custom_fonts = get_or<std::vector<CustomFontEntry>>(j, "custom_fonts", {});
}

inline void to_json(json& j, const AppStateData& d) {
    j = json{
        {"instances", d.instances}, {"shared_mods", d.shared_mods},
        {"servers", d.servers}, {"accounts", d.accounts}, {"settings", d.settings}
    };
    put_opt(j, "active_account_id", d.active_account_id);
}
inline void from_json(const json& j, AppStateData& d) {
    d.instances = get_or<std::vector<Instance>>(j, "instances", {});
    d.shared_mods = get_or<std::vector<SharedMod>>(j, "shared_mods", {});
    d.servers = get_or<std::vector<ServerProfile>>(j, "servers", {});
    d.accounts = get_or<std::vector<Account>>(j, "accounts", {});
    d.active_account_id = get_opt<std::string>(j, "active_account_id");
    if (j.contains("settings") && j["settings"].is_object()) {
        d.settings = j["settings"].get<LauncherSettings>();
    }
}

inline void to_json(json& j, const JavaInstallation& ji) {
    j = json{{"path", ji.path}, {"version", ji.version}, {"major", ji.major}, {"vendor", ji.vendor}, {"portable", ji.portable}};
}

inline void to_json(json& j, const InstalledMod& im) {
    j = json{
        {"filename", im.filename},
        {"enabled", im.enabled},
        {"size_bytes", im.size_bytes},
        {"is_shared", im.is_shared},
        {"loaders", im.loaders},
        {"mod_name", im.mod_name}
    };
}

} // namespace tarn
