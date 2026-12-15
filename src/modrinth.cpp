#include "modrinth.hpp"
#include "platform.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <deque>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace tarn::modrinth {

namespace {

constexpr const char* API_BASE = "https://api.modrinth.com/v2";

json mr_get(const std::string& url) {
    auto r = plat::http_request("GET", url, "", {{"User-Agent", "TarnLauncher/1.2.0"}});
    if (!r.error.empty() || r.status < 200 || r.status >= 300) {
        throw std::runtime_error("Modrinth request failed (" + std::to_string(r.status) + "): " + r.error);
    }
    return json::parse(r.body);
}

std::optional<json> parse_version_obj(const json& v) {
    if (!v.contains("files") || !v["files"].is_array() || v["files"].empty()) return std::nullopt;
    const json* primary = &v["files"][0];
    for (const auto& f : v["files"]) {
        if (f.value("primary", false)) { primary = &f; break; }
    }
    if (!primary->contains("url") || !primary->contains("filename")) return std::nullopt;
    json deps = json::array();
    if (v.contains("dependencies") && v["dependencies"].is_array()) {
        for (const auto& d : v["dependencies"]) {
            deps.push_back({
                {"version_id", d.contains("version_id") && d["version_id"].is_string() ? d["version_id"] : json(nullptr)},
                {"project_id", d.contains("project_id") && d["project_id"].is_string() ? d["project_id"] : json(nullptr)},
                {"dependency_type", d.value("dependency_type", "optional")}
            });
        }
    }
    return json{
        {"id", v.value("id", "")},
        {"project_id", v.value("project_id", "")},
        {"name", v.value("name", (*primary)["filename"].get<std::string>())},
        {"version_number", v.value("version_number", "")},
        {"game_versions", v.value("game_versions", json::array())},
        {"loaders", v.value("loaders", json::array())},
        {"filename", (*primary)["filename"].get<std::string>()},
        {"download_url", (*primary)["url"].get<std::string>()},
        {"size", primary->value("size", (uint64_t)0)},
        {"dependencies", deps}
    };
}

std::string extract_toml_field(const std::string& content, const std::string& key) {
    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line)) {
        size_t p = line.find_first_not_of(" \t");
        if (p == std::string::npos) continue;
        std::string t = line.substr(p);
        if (t.rfind(key, 0) == 0) {
            size_t eq = t.find('=');
            if (eq == std::string::npos) continue;
            std::string val = t.substr(eq + 1);
            size_t a = val.find_first_not_of(" \t\"'");
            size_t b = val.find_last_not_of(" \t\r\n\"'");
            if (a != std::string::npos && b != std::string::npos && b >= a) {
                std::string cleaned = val.substr(a, b - a + 1);
                if (cleaned.find("${") == std::string::npos) return cleaned;
            }
        }
    }
    return "";
}

void inspect_jar_meta(const fs::path& jar, const std::string& fallback_fn,
                      std::string& title_out, std::optional<std::string>& ver_out,
                      std::vector<std::string>& loaders_out) {
    title_out = fallback_fn;
    if (title_out.size() > 9 && title_out.substr(title_out.size() - 9) == ".disabled") {
        title_out.resize(title_out.size() - 9);
    }
    if (title_out.size() > 4 && title_out.substr(title_out.size() - 4) == ".jar") {
        title_out.resize(title_out.size() - 4);
    }
    loaders_out.clear();
    auto add_loader = [&](const std::string& l) {
        if (std::find(loaders_out.begin(), loaders_out.end(), l) == loaders_out.end()) {
            loaders_out.push_back(l);
        }
    };
    bool got_title = false;

    if (auto txt = plat::read_zip_entry_text(jar, "fabric.mod.json")) {
        add_loader("fabric");
        try {
            json j = json::parse(*txt);
            if (!got_title) {
                title_out = j.value("name", j.value("id", title_out));
                got_title = true;
            }
            if (!ver_out && j.contains("version") && j["version"].is_string()) {
                ver_out = j["version"].get<std::string>();
            }
        } catch (...) {}
    }
    if (auto txt = plat::read_zip_entry_text(jar, "quilt.mod.json")) {
        add_loader("quilt");
        try {
            json j = json::parse(*txt);
            if (j.contains("quilt_loader")) {
                const auto& ql = j["quilt_loader"];
                if (!got_title && ql.contains("metadata") && ql["metadata"].contains("name")) {
                    title_out = ql["metadata"]["name"].get<std::string>();
                    got_title = true;
                }
                if (!ver_out && ql.contains("version") && ql["version"].is_string()) {
                    ver_out = ql["version"].get<std::string>();
                }
            }
        } catch (...) {}
    }
    if (auto txt = plat::read_zip_entry_text(jar, "META-INF/neoforge.mods.toml")) {
        add_loader("neoforge");
        if (!got_title) {
            std::string dn = extract_toml_field(*txt, "displayName");
            if (!dn.empty()) { title_out = dn; got_title = true; }
        }
        if (!ver_out) {
            std::string dv = extract_toml_field(*txt, "version");
            if (!dv.empty()) ver_out = dv;
        }
    }
    if (auto txt = plat::read_zip_entry_text(jar, "META-INF/mods.toml")) {
        // Older NeoForge (1.20.4) used mods.toml with neoforge dependency; check content
        std::string low = *txt;
        std::transform(low.begin(), low.end(), low.begin(), ::tolower);
        if (low.find("neoforge") != std::string::npos) add_loader("neoforge");
        if (low.find("modid=\"forge\"") != std::string::npos || low.find("modid = \"forge\"") != std::string::npos ||
            low.find("neoforge") == std::string::npos) {
            add_loader("forge");
        }
        if (!got_title) {
            std::string dn = extract_toml_field(*txt, "displayName");
            if (!dn.empty()) { title_out = dn; got_title = true; }
        }
        if (!ver_out) {
            std::string dv = extract_toml_field(*txt, "version");
            if (!dv.empty()) ver_out = dv;
        }
    }
    if (auto txt = plat::read_zip_entry_text(jar, "paper-plugin.yml")) {
        add_loader("paper");
        if (!got_title) {
            std::istringstream iss(*txt);
            std::string line;
            while (std::getline(iss, line)) {
                if (line.rfind("name:", 0) == 0) {
                    std::string v = line.substr(5);
                    size_t a = v.find_first_not_of(" \t\"'");
                    size_t b = v.find_last_not_of(" \t\r\n\"'");
                    if (a != std::string::npos && b >= a) { title_out = v.substr(a, b - a + 1); got_title = true; }
                    break;
                }
            }
        }
    } else if (auto txt = plat::read_zip_entry_text(jar, "plugin.yml")) {
        add_loader("paper");
        if (!got_title) {
            std::istringstream iss(*txt);
            std::string line;
            while (std::getline(iss, line)) {
                if (line.rfind("name:", 0) == 0) {
                    std::string v = line.substr(5);
                    size_t a = v.find_first_not_of(" \t\"'");
                    size_t b = v.find_last_not_of(" \t\r\n\"'");
                    if (a != std::string::npos && b >= a) { title_out = v.substr(a, b - a + 1); got_title = true; }
                    break;
                }
            }
        }
    }

    // Fallback heuristic on filename if no metadata descriptor found
    if (loaders_out.empty()) {
        std::string low = fallback_fn;
        std::transform(low.begin(), low.end(), low.begin(), ::tolower);
        if (low.find("neoforge") != std::string::npos) add_loader("neoforge");
        else if (low.find("fabric") != std::string::npos) add_loader("fabric");
        else if (low.find("quilt") != std::string::npos) add_loader("quilt");
        else if (low.find("forge") != std::string::npos) add_loader("forge");
    }
}

} // namespace

json search(const std::string& query, const std::string& project_type,
            const std::optional<std::string>& mc_version, const std::optional<std::string>& loader,
            const std::string& index, uint32_t offset, uint32_t limit) {
    std::vector<std::string> facets;
    facets.push_back("[\"project_type:" + project_type + "\"]");
    if (mc_version && !mc_version->empty()) facets.push_back("[\"versions:" + *mc_version + "\"]");
    if (loader && !loader->empty() && *loader != "vanilla") {
        std::string l = *loader;
        std::transform(l.begin(), l.end(), l.begin(), ::tolower);
        facets.push_back("[\"categories:" + l + "\"]");
    }
    std::string fparam = "[";
    for (size_t i = 0; i < facets.size(); ++i) {
        if (i > 0) fparam += ",";
        fparam += facets[i];
    }
    fparam += "]";

    std::string safe_idx = (index == "downloads" || index == "follows" || index == "newest" || index == "updated")
        ? index : "relevance";
    uint32_t clamped = std::clamp(limit, 1u, 50u);

    std::string url = std::string(API_BASE) + "/search?query=" + plat::url_encode(query) +
                      "&facets=" + plat::url_encode(fparam) +
                      "&index=" + safe_idx +
                      "&offset=" + std::to_string(offset) +
                      "&limit=" + std::to_string(clamped);

    json data = mr_get(url);
    json hits = json::array();
    if (data.contains("hits") && data["hits"].is_array()) {
        for (const auto& h : data["hits"]) {
            hits.push_back({
                {"project_id", h.value("project_id", "")},
                {"slug", h.value("slug", "")},
                {"title", h.value("title", "")},
                {"description", h.value("description", "")},
                {"author", h.value("author", "Unknown")},
                {"icon_url", h.contains("icon_url") && h["icon_url"].is_string() ? h["icon_url"] : json(nullptr)},
                {"downloads", h.value("downloads", (uint64_t)0)},
                {"project_type", h.value("project_type", project_type)},
                {"categories", h.value("categories", json::array())},
                {"versions", h.value("versions", json::array())},
                {"server_side", h.value("server_side", "unknown")},
                {"client_side", h.value("client_side", "unknown")}
            });
        }
    }
    return json{
        {"hits", hits},
        {"total_hits", data.value("total_hits", (uint64_t)0)},
        {"offset", offset},
        {"limit", clamped}
    };
}

json search_server(
    const std::string& query,
    const std::string& software,
    const std::optional<std::string>& mc_version,
    const std::string& index,
    uint32_t offset,
    uint32_t limit
) {
    std::string sw = software;
    std::transform(sw.begin(), sw.end(), sw.begin(), ::tolower);

    std::vector<std::string> facets;
    facets.push_back("[\"project_type:mod\"]");
    if (mc_version && !mc_version->empty()) {
        facets.push_back("[\"versions:" + *mc_version + "\"]");
    }
    if (sw == "fabric") {
        facets.push_back("[\"categories:fabric\"]");
        facets.push_back("[\"server_side:required\",\"server_side:optional\"]");
    } else if (sw == "neoforge") {
        facets.push_back("[\"categories:neoforge\"]");
        facets.push_back("[\"server_side:required\",\"server_side:optional\"]");
    } else if (sw == "purpur") {
        facets.push_back("[\"categories:purpur\",\"categories:paper\",\"categories:spigot\",\"categories:bukkit\"]");
    } else if (sw == "paper") {
        facets.push_back("[\"categories:paper\",\"categories:spigot\",\"categories:bukkit\"]");
    } else {
        facets.push_back("[\"server_side:required\",\"server_side:optional\"]");
    }

    std::string fparam = "[";
    for (size_t i = 0; i < facets.size(); ++i) {
        if (i > 0) fparam += ",";
        fparam += facets[i];
    }
    fparam += "]";

    std::string safe_idx = (index == "downloads" || index == "follows" || index == "newest" || index == "updated")
        ? index : "downloads";
    uint32_t clamped = std::clamp(limit, 1u, 50u);

    std::string url = std::string(API_BASE) + "/search?query=" + plat::url_encode(query) +
                      "&facets=" + plat::url_encode(fparam) +
                      "&index=" + safe_idx +
                      "&offset=" + std::to_string(offset) +
                      "&limit=" + std::to_string(clamped);

    json data = mr_get(url);
    json hits = json::array();
    if (data.contains("hits") && data["hits"].is_array()) {
        for (const auto& h : data["hits"]) {
            hits.push_back({
                {"project_id", h.value("project_id", "")},
                {"slug", h.value("slug", "")},
                {"title", h.value("title", "")},
                {"description", h.value("description", "")},
                {"author", h.value("author", "Unknown")},
                {"icon_url", h.contains("icon_url") && h["icon_url"].is_string() ? h["icon_url"] : json(nullptr)},
                {"downloads", h.value("downloads", (uint64_t)0)},
                {"project_type", h.value("project_type", "mod")},
                {"categories", h.value("categories", json::array())},
                {"versions", h.value("versions", json::array())},
                {"server_side", h.value("server_side", "unknown")},
                {"client_side", h.value("client_side", "unknown")}
            });
        }
    }
    return json{
        {"hits", hits},
        {"total_hits", data.value("total_hits", (uint64_t)0)},
        {"offset", offset},
        {"limit", clamped}
    };
}

static json get_project_versions_multi(
    const std::string& project_id,
    const std::optional<std::string>& mc_version,
    const std::vector<std::string>& loaders_list
) {
    std::vector<std::string> qs;
    if (mc_version && !mc_version->empty()) {
        qs.push_back("game_versions=" + plat::url_encode("[\"" + *mc_version + "\"]"));
    }
    if (!loaders_list.empty()) {
        json larr = json::array();
        for (const auto& l : loaders_list) larr.push_back(l);
        qs.push_back("loaders=" + plat::url_encode(larr.dump()));
    }
    std::string url = std::string(API_BASE) + "/project/" + project_id + "/version";
    if (!qs.empty()) {
        url += "?";
        for (size_t i = 0; i < qs.size(); ++i) {
            if (i > 0) url += "&";
            url += qs[i];
        }
    }
    json arr = mr_get(url);
    json out = json::array();
    if (arr.is_array()) {
        for (size_t i = 0; i < arr.size() && i < 20; ++i) {
            if (auto parsed = parse_version_obj(arr[i])) out.push_back(*parsed);
        }
    }
    return out;
}

json install_server_mod_with_dependencies(
    const LauncherPaths& paths,
    const std::string& server_id,
    const std::string& software,
    const std::string& project_id,
    const std::string& project_title,
    const std::optional<std::string>& mc_version
) {
    std::string sw = software;
    std::transform(sw.begin(), sw.end(), sw.begin(), ::tolower);
    if (sw == "vanilla") {
        throw std::runtime_error("Vanilla servers do not support mods or plugins. Create a Fabric, Paper, or Purpur server instead.");
    }

    std::vector<std::string> loaders_list;
    std::string subdir = "mods";
    if (sw == "fabric") {
        loaders_list = {"fabric"};
        subdir = "mods";
    } else if (sw == "neoforge") {
        loaders_list = {"neoforge"};
        subdir = "mods";
    } else if (sw == "purpur") {
        loaders_list = {"purpur", "paper", "spigot", "bukkit"};
        subdir = "plugins";
    } else {
        loaders_list = {"paper", "spigot", "bukkit"};
        subdir = "plugins";
    }

    json versions = get_project_versions_multi(project_id, mc_version, loaders_list);
    if (!versions.is_array() || versions.empty()) {
        throw std::runtime_error("No compatible server build of " + project_title + " found for " +
                                 sw + " " + mc_version.value_or(""));
    }

    fs::path target_dir = paths.server_dir(server_id) / subdir;
    std::error_code ec;
    fs::create_directories(target_dir, ec);

    struct QueueItem {
        json ver;
        std::string title;
        bool is_dep = false;
    };
    std::deque<QueueItem> queue;
    std::set<std::string> visited;
    visited.insert(versions[0]["project_id"].get<std::string>());
    queue.push_back({versions[0], project_title, false});

    std::string main_filename;
    std::vector<std::string> dep_names;
    size_t processed = 0;

    while (!queue.empty() && processed < 20) {
        auto item = queue.front();
        queue.pop_front();
        ++processed;

        std::string fn = sanitize_filename(item.ver["filename"].get<std::string>());
        fs::path dest_path = target_dir / fn;
        if (!fs::exists(dest_path)) {
            std::string err;
            if (!plat::http_download_file(item.ver["download_url"].get<std::string>(), dest_path, err)) {
                throw std::runtime_error("Failed downloading " + fn + ": " + err);
            }
        }
        if (!item.is_dep) main_filename = fn;

        if (item.is_dep) {
            std::string title = item.title;
            if (title.empty()) {
                try {
                    json pj = mr_get(std::string(API_BASE) + "/project/" + item.ver["project_id"].get<std::string>());
                    title = pj.value("title", fn);
                } catch (...) {
                    title = fn;
                }
            }
            dep_names.push_back(title);
        }

        if (item.ver.contains("dependencies") && item.ver["dependencies"].is_array()) {
            for (const auto& dep : item.ver["dependencies"]) {
                if (dep.value("dependency_type", "") != "required") continue;
                std::string dep_pid = dep.contains("project_id") && dep["project_id"].is_string()
                    ? dep["project_id"].get<std::string>() : "";
                if (!dep_pid.empty() && visited.count(dep_pid)) continue;

                std::optional<json> dv;
                if (dep.contains("version_id") && dep["version_id"].is_string()) {
                    try {
                        json raw = mr_get(std::string(API_BASE) + "/version/" + dep["version_id"].get<std::string>());
                        dv = parse_version_obj(raw);
                    } catch (...) {}
                } else if (!dep_pid.empty()) {
                    try {
                        json list = get_project_versions_multi(dep_pid, mc_version, loaders_list);
                        if (list.is_array() && !list.empty()) dv = list[0];
                    } catch (...) {}
                }

                if (dv && visited.insert((*dv)["project_id"].get<std::string>()).second) {
                    queue.push_back({*dv, "", true});
                }
            }
        }
    }

    return json{
        {"main_mod", project_title},
        {"filename", main_filename},
        {"folder", subdir},
        {"dependencies", dep_names}
    };
}

json get_project_versions(const std::string& project_id,
                          const std::optional<std::string>& mc_version,
                          const std::optional<std::string>& loader) {
    std::vector<std::string> qs;
    if (mc_version && !mc_version->empty()) {
        qs.push_back("game_versions=" + plat::url_encode("[\"" + *mc_version + "\"]"));
    }
    if (loader && !loader->empty() && *loader != "vanilla") {
        std::string l = *loader;
        std::transform(l.begin(), l.end(), l.begin(), ::tolower);
        qs.push_back("loaders=" + plat::url_encode("[\"" + l + "\"]"));
    }
    std::string url = std::string(API_BASE) + "/project/" + project_id + "/version";
    if (!qs.empty()) {
        url += "?";
        for (size_t i = 0; i < qs.size(); ++i) {
            if (i > 0) url += "&";
            url += qs[i];
        }
    }
    json arr = mr_get(url);
    json out = json::array();
    if (arr.is_array()) {
        for (size_t i = 0; i < arr.size() && i < 20; ++i) {
            if (auto parsed = parse_version_obj(arr[i])) out.push_back(*parsed);
        }
    }
    return out;
}

std::pair<std::vector<SharedMod>, std::vector<std::string>> download_mod_with_dependencies(
    const LauncherPaths& paths,
    const std::string& project_id,
    const std::string& project_title,
    const std::optional<std::string>& mc_version,
    const std::optional<std::string>& loader,
    const std::optional<std::string>& apply_instance_id
) {
    json versions = get_project_versions(project_id, mc_version, loader);
    if (!versions.is_array() || versions.empty()) {
        throw std::runtime_error("No compatible build of " + project_title + " found for " +
                                 mc_version.value_or("this version") + " " + loader.value_or(""));
    }

    struct QueueItem {
        json ver;
        std::string title;
        bool is_dep = false;
    };

    std::deque<QueueItem> queue;
    std::set<std::string> visited;
    visited.insert(versions[0]["project_id"].get<std::string>());
    queue.push_back({versions[0], project_title, false});

    std::vector<SharedMod> saved;
    std::vector<std::string> dep_names;
    size_t processed = 0;

    while (!queue.empty() && processed < 24) {
        auto item = queue.front();
        queue.pop_front();
        ++processed;

        std::string fn = sanitize_filename(item.ver["filename"].get<std::string>());
        fs::path shared_path = paths.mod_library_dir / fn;
        uint64_t sz = item.ver.value("size", (uint64_t)0);

        if (!fs::exists(shared_path)) {
            std::string err;
            if (!plat::http_download_file(item.ver["download_url"].get<std::string>(), shared_path, err)) {
                throw std::runtime_error("Failed downloading " + fn + ": " + err);
            }
        }
        std::error_code ec;
        sz = fs::file_size(shared_path, ec);

        if (apply_instance_id && !apply_instance_id->empty()) {
            fs::path mc_dir = paths.ensure_instance_dirs(*apply_instance_id);
            link_or_copy(shared_path, mc_dir / "mods" / fn);
        }

        std::string title = item.title;
        if (title.empty()) {
            try {
                json pj = mr_get(std::string(API_BASE) + "/project/" + item.ver["project_id"].get<std::string>());
                title = pj.value("title", item.ver.value("name", fn));
            } catch (...) {
                title = item.ver.value("name", fn);
            }
        }
        if (item.is_dep) dep_names.push_back(title);

        SharedMod sm;
        sm.id = plat::uuid_v4();
        sm.filename = fn;
        sm.title = title;
        sm.project_id = item.ver["project_id"].get<std::string>();
        sm.version_number = item.ver.value("version_number", "");
        sm.mc_versions = item.ver.value("game_versions", std::vector<std::string>{});
        sm.loaders = item.ver.value("loaders", std::vector<std::string>{});
        sm.source = "modrinth";
        sm.size_bytes = sz;
        sm.added_at = plat::iso8601_now();
        saved.push_back(sm);

        // Resolve required dependencies recursively
        if (item.ver.contains("dependencies") && item.ver["dependencies"].is_array()) {
            for (const auto& dep : item.ver["dependencies"]) {
                if (dep.value("dependency_type", "") != "required") continue;
                std::string dep_pid = dep.contains("project_id") && dep["project_id"].is_string()
                    ? dep["project_id"].get<std::string>() : "";
                if (!dep_pid.empty() && visited.count(dep_pid)) continue;

                std::optional<json> dv;
                if (dep.contains("version_id") && dep["version_id"].is_string()) {
                    try {
                        json raw = mr_get(std::string(API_BASE) + "/version/" + dep["version_id"].get<std::string>());
                        dv = parse_version_obj(raw);
                    } catch (...) {}
                } else if (!dep_pid.empty()) {
                    try {
                        json list = get_project_versions(dep_pid, mc_version, loader);
                        if (list.is_array() && !list.empty()) dv = list[0];
                    } catch (...) {}
                }

                if (dv && visited.insert((*dv)["project_id"].get<std::string>()).second) {
                    queue.push_back({*dv, "", true});
                }
            }
        }
    }

    return {saved, dep_names};
}

std::string install_asset_file(const LauncherPaths& paths, const std::string& instance_id,
                               const std::string& project_type, const std::string& download_url,
                               const std::string& filename) {
    fs::path mc_dir = paths.ensure_instance_dirs(instance_id);
    std::string sub = (project_type == "resourcepack") ? "resourcepacks"
                    : (project_type == "shader") ? "shaderpacks" : "mods";
    std::string safe = sanitize_filename(filename);
    std::string err;
    if (!plat::http_download_file(download_url, mc_dir / sub / safe, err)) {
        throw std::runtime_error("Download failed: " + err);
    }
    return safe;
}

Instance install_modpack(const LauncherPaths& paths, const std::string& pack_title, const std::string& mrpack_url) {
    fs::path tmp_pack = paths.meta_dir / (plat::uuid_v4() + ".mrpack");
    std::string err;
    if (!plat::http_download_file(mrpack_url, tmp_pack, err)) {
        throw std::runtime_error("Failed downloading modpack: " + err);
    }
    auto idx_text = plat::read_zip_entry_text(tmp_pack, "modrinth.index.json");
    if (!idx_text) {
        std::error_code ec;
        fs::remove(tmp_pack, ec);
        throw std::runtime_error("Missing modrinth.index.json in modpack");
    }
    json idx = json::parse(*idx_text);
    const auto& deps = idx["dependencies"];
    std::string mc_ver = deps.value("minecraft", "");
    if (mc_ver.empty()) throw std::runtime_error("Modpack missing minecraft dependency");

    std::string loader = "fabric";
    std::optional<std::string> loader_ver;
    if (deps.contains("fabric-loader")) { loader = "fabric"; loader_ver = deps["fabric-loader"].get<std::string>(); }
    else if (deps.contains("quilt-loader")) { loader = "quilt"; loader_ver = deps["quilt-loader"].get<std::string>(); }
    else if (deps.contains("neoforge")) { loader = "neoforge"; loader_ver = deps["neoforge"].get<std::string>(); }
    else if (deps.contains("forge")) { loader = "forge"; loader_ver = deps["forge"].get<std::string>(); }

    std::string iid = plat::uuid_v4();
    fs::path mc_dir = paths.ensure_instance_dirs(iid);

    // Extract overrides
    fs::path tmp_ext = paths.meta_dir / ("ext-" + iid);
    std::string zerr;
    plat::extract_zip(tmp_pack, tmp_ext, {}, zerr);
    std::error_code ec;
    for (const char* ov : {"overrides", "client-overrides"}) {
        fs::path ov_dir = tmp_ext / ov;
        if (fs::exists(ov_dir, ec)) {
            fs::copy(ov_dir, mc_dir, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        }
    }
    fs::remove_all(tmp_ext, ec);
    fs::remove(tmp_pack, ec);

    // Download modpack files
    if (idx.contains("files") && idx["files"].is_array()) {
        std::vector<std::pair<std::string, fs::path>> dls;
        for (const auto& f : idx["files"]) {
            if (f.contains("env") && f["env"].value("client", "") == "unsupported") continue;
            std::string rel = f.value("path", "");
            if (rel.empty() || rel.find("..") != std::string::npos || rel[0] == '/') continue;
            if (!f.contains("downloads") || !f["downloads"].is_array() || f["downloads"].empty()) continue;
            dls.emplace_back(f["downloads"][0].get<std::string>(), mc_dir / fs::path(rel));
        }
        std::atomic<size_t> cursor{0};
        size_t nt = (std::min)((size_t)8, dls.size());
        std::vector<std::thread> threads;
        for (size_t t = 0; t < nt; ++t) {
            threads.emplace_back([&]() {
                while (true) {
                    size_t i = cursor.fetch_add(1);
                    if (i >= dls.size()) return;
                    std::string derr;
                    plat::http_download_file(dls[i].first, dls[i].second, derr);
                }
            });
        }
        for (auto& th : threads) th.join();
    }

    Instance inst;
    inst.id = iid;
    inst.name = idx.value("name", pack_title);
    if (inst.name.empty()) inst.name = pack_title;
    inst.mc_version = mc_ver;
    inst.loader = loader;
    inst.loader_version = loader_ver;
    inst.icon = "pack";
    inst.group = "Modpacks";
    inst.created_at = plat::iso8601_now();
    inst.notes = "Installed from Modrinth (" + pack_title + ")";
    return inst;
}

std::vector<SharedMod> import_local_jars(const LauncherPaths& paths, const std::optional<std::string>& apply_instance_id) {
    auto files = plat::pick_files_dialog("Import Local Minecraft Mods (.jar)", "Minecraft Mods", {"jar"}, true);
    std::vector<SharedMod> out;
    for (const auto& src : files) {
        std::string safe = sanitize_filename(src.filename().string());
        fs::path dst = paths.mod_library_dir / safe;
        std::error_code ec;
        fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        if (ec) throw std::runtime_error("Failed copying " + safe + ": " + ec.message());

        if (apply_instance_id && !apply_instance_id->empty()) {
            fs::path mc_dir = paths.ensure_instance_dirs(*apply_instance_id);
            link_or_copy(dst, mc_dir / "mods" / safe);
        }

        SharedMod sm;
        sm.id = plat::uuid_v4();
        sm.filename = safe;
        inspect_jar_meta(dst, safe, sm.title, sm.version_number, sm.loaders);
        sm.source = "local";
        sm.size_bytes = fs::file_size(dst, ec);
        sm.added_at = plat::iso8601_now();
        out.push_back(sm);
    }
    return out;
}

void apply_shared_mod(const LauncherPaths& paths, const std::string& instance_id, const std::string& filename) {
    std::string safe = sanitize_filename(filename);
    fs::path src = paths.mod_library_dir / safe;
    if (!fs::exists(src)) throw std::runtime_error("Mod " + safe + " not found in shared library");
    fs::path mc_dir = paths.ensure_instance_dirs(instance_id);
    std::error_code ec;
    fs::remove(mc_dir / "mods" / (safe + ".disabled"), ec);
    link_or_copy(src, mc_dir / "mods" / safe);
}

void remove_shared_mod(const LauncherPaths& paths, const std::string& instance_id, const std::string& filename) {
    std::string safe = sanitize_filename(filename);
    fs::path mdir = paths.instance_mc_dir(instance_id) / "mods";
    std::error_code ec;
    fs::remove(mdir / safe, ec);
    fs::remove(mdir / (safe + ".disabled"), ec);
}

std::vector<InstalledMod> list_instance_mods(const LauncherPaths& paths, const std::string& instance_id) {
    fs::path mdir = paths.instance_mc_dir(instance_id) / "mods";
    std::vector<InstalledMod> out;
    std::error_code ec;
    if (!fs::exists(mdir, ec)) return out;
    for (const auto& entry : fs::directory_iterator(mdir, ec)) {
        if (!entry.is_regular_file()) continue;
        std::string fn = entry.path().filename().string();
        bool is_jar = fn.size() > 4 && fn.substr(fn.size() - 4) == ".jar";
        bool is_dis = fn.size() > 13 && fn.substr(fn.size() - 13) == ".jar.disabled";
        if (!is_jar && !is_dis) continue;
        std::string base = is_dis ? fn.substr(0, fn.size() - 9) : fn;
        std::string mod_name;
        std::vector<std::string> loaders;
        inspect_jar_loaders(entry.path(), fn, mod_name, loaders);
        out.push_back({fn, is_jar, entry.file_size(ec), fs::exists(paths.mod_library_dir / base, ec), loaders, mod_name});
    }
    std::sort(out.begin(), out.end(), [](const InstalledMod& a, const InstalledMod& b) {
        return a.filename < b.filename;
    });
    return out;
}

void inspect_jar_loaders(const fs::path& jar, const std::string& fallback_fn, std::string& title_out, std::vector<std::string>& loaders_out) {
    std::optional<std::string> ver_unused;
    inspect_jar_meta(jar, fallback_fn, title_out, ver_unused, loaders_out);
}

std::string toggle_instance_mod(const LauncherPaths& paths, const std::string& instance_id, const std::string& filename) {
    fs::path mdir = paths.instance_mc_dir(instance_id) / "mods";
    fs::path src = mdir / filename;
    if (!fs::exists(src)) throw std::runtime_error("Mod not found");
    std::string next = (filename.size() > 9 && filename.substr(filename.size() - 9) == ".disabled")
        ? filename.substr(0, filename.size() - 9)
        : (filename + ".disabled");
    fs::rename(src, mdir / next);
    return next;
}

void delete_instance_mod(const LauncherPaths& paths, const std::string& instance_id, const std::string& filename) {
    std::error_code ec;
    fs::remove(paths.instance_mc_dir(instance_id) / "mods" / filename, ec);
}

} // namespace tarn::modrinth
