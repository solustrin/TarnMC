#include "loaders.hpp"
#include "platform.hpp"

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace tarn::loaders {

namespace {

json http_get_json(const std::string& url) {
    auto r = plat::http_request("GET", url);
    if (!r.error.empty() || r.status < 200 || r.status >= 300) {
        throw std::runtime_error("HTTP error fetching " + url + ": " + r.error);
    }
    return json::parse(r.body);
}

void run_forge_like_installer(const LauncherPaths& paths, const std::string& java_path,
                              const std::string& installer_url, const std::string& tag) {
    fs::path installer_path = paths.meta_dir / (tag + "-installer.jar");
    if (!fs::exists(installer_path)) {
        std::string err;
        if (!plat::http_download_file(installer_url, installer_path, err)) {
            throw std::runtime_error("Failed downloading loader installer: " + err);
        }
    }
    fs::path lp = paths.root / "launcher_profiles.json";
    if (!fs::exists(lp)) {
        std::ofstream ofs(lp);
        ofs << "{\"profiles\":{}}";
    }
    auto res = plat::run_process_capture(
        java_path, {"-jar", installer_path.string(), "--installClient", paths.root.string()}
    );
    if (res.exit_code != 0) {
        throw std::runtime_error("Loader installer failed (exit " + std::to_string(res.exit_code) + "): " + res.stderr_str);
    }
}

} // namespace

std::vector<LoaderVersionOption> fetch_versions(const std::string& loader, const std::string& mc_version) {
    std::vector<LoaderVersionOption> out;
    if (loader == "fabric") {
        auto data = http_get_json("https://meta.fabricmc.net/v2/versions/loader/" + plat::url_encode(mc_version));
        if (data.is_array()) {
            for (size_t i = 0; i < data.size() && i < 25; ++i) {
                if (data[i].contains("loader") && data[i]["loader"].contains("version")) {
                    out.push_back({
                        data[i]["loader"]["version"].get<std::string>(),
                        data[i]["loader"].value("stable", false)
                    });
                }
            }
        }
    } else if (loader == "quilt") {
        auto data = http_get_json("https://meta.quiltmc.org/v3/versions/loader/" + plat::url_encode(mc_version));
        if (data.is_array()) {
            for (size_t i = 0; i < data.size() && i < 25; ++i) {
                if (data[i].contains("loader") && data[i]["loader"].contains("version")) {
                    std::string v = data[i]["loader"]["version"].get<std::string>();
                    out.push_back({v, v.find("beta") == std::string::npos && v.find("alpha") == std::string::npos});
                }
            }
        }
    } else if (loader == "neoforge") {
        auto data = http_get_json("https://maven.neoforged.net/api/maven/versions/releases/net/neoforged/neoforge");
        std::string prefix;
        if (mc_version.rfind("1.", 0) == 0) {
            std::string rest = mc_version.substr(2);
            prefix = (rest.find('.') != std::string::npos) ? (rest + ".") : (rest + ".0.");
        } else {
            size_t dots = (size_t)std::count(mc_version.begin(), mc_version.end(), '.');
            prefix = (dots == 1) ? (mc_version + ".0.") : (mc_version + ".");
        }
        if (data.contains("versions") && data["versions"].is_array()) {
            const auto& arr = data["versions"];
            for (auto it = arr.rbegin(); it != arr.rend() && out.size() < 25; ++it) {
                if (!it->is_string()) continue;
                std::string s = it->get<std::string>();
                if (s.rfind(prefix, 0) == 0) {
                    out.push_back({s, s.find("beta") == std::string::npos && s.find("alpha") == std::string::npos});
                }
            }
        }
    } else if (loader == "forge") {
        auto data = http_get_json("https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json");
        if (data.contains("promos") && data["promos"].is_object()) {
            const auto& promos = data["promos"];
            std::string rec = mc_version + "-recommended";
            std::string lat = mc_version + "-latest";
            if (promos.contains(rec) && promos[rec].is_string()) {
                out.push_back({promos[rec].get<std::string>(), true});
            }
            if (promos.contains(lat) && promos[lat].is_string()) {
                std::string lv = promos[lat].get<std::string>();
                if (out.empty() || out[0].version != lv) out.push_back({lv, false});
            }
        }
    }
    return out;
}

std::optional<json> resolve_profile(
    const LauncherPaths& paths,
    const std::string& java_path,
    const std::string& loader,
    const std::string& mc_version,
    const std::optional<std::string>& loader_version
) {
    if (loader == "vanilla" || loader.empty()) return std::nullopt;

    std::string lver = (loader_version && !loader_version->empty()) ? *loader_version : "";
    if (lver.empty()) {
        auto list = fetch_versions(loader, mc_version);
        if (list.empty()) throw std::runtime_error("No " + loader + " build found for Minecraft " + mc_version);
        lver = list[0].version;
    }

    if (loader == "fabric" || loader == "quilt") {
        std::string pid = loader + "-loader-" + lver + "-" + mc_version;
        fs::path cache = paths.versions_dir / pid / (pid + ".json");
        if (fs::exists(cache)) {
            std::ifstream ifs(cache);
            return json::parse(ifs);
        }
        std::string url = (loader == "fabric")
            ? ("https://meta.fabricmc.net/v2/versions/loader/" + plat::url_encode(mc_version) + "/" + plat::url_encode(lver) + "/profile/json")
            : ("https://meta.quiltmc.org/v3/versions/loader/" + plat::url_encode(mc_version) + "/" + plat::url_encode(lver) + "/profile/json");
        json profile = http_get_json(url);
        std::error_code ec;
        fs::create_directories(cache.parent_path(), ec);
        std::ofstream ofs(cache);
        ofs << profile.dump(2);
        return profile;
    }

    if (loader == "neoforge") {
        std::string pid = "neoforge-" + lver;
        fs::path profile_path = paths.versions_dir / pid / (pid + ".json");
        if (!fs::exists(profile_path)) {
            std::string url = "https://maven.neoforged.net/releases/net/neoforged/neoforge/" + lver + "/neoforge-" + lver + "-installer.jar";
            run_forge_like_installer(paths, java_path, url, pid);
        }
        if (!fs::exists(profile_path)) throw std::runtime_error("NeoForge profile missing after install");
        std::ifstream ifs(profile_path);
        return json::parse(ifs);
    }

    if (loader == "forge") {
        std::string full_ver = mc_version + "-" + lver;
        std::string pid = mc_version + "-forge-" + lver;
        fs::path profile_path = paths.versions_dir / pid / (pid + ".json");
        if (!fs::exists(profile_path)) {
            std::string url = "https://maven.minecraftforge.net/net/minecraftforge/forge/" + full_ver + "/forge-" + full_ver + "-installer.jar";
            run_forge_like_installer(paths, java_path, url, pid);
        }
        if (!fs::exists(profile_path)) throw std::runtime_error("Forge profile missing after install");
        std::ifstream ifs(profile_path);
        return json::parse(ifs);
    }

    return std::nullopt;
}

} // namespace tarn::loaders
