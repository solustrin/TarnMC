#include "minecraft.hpp"
#include "accounts.hpp"
#include "java.hpp"
#include "loaders.hpp"
#include "skin_agent_bundle.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace tarn::mc {

namespace {

constexpr const char* MANIFEST_URL = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";

struct DownloadTask {
    std::string url;
    fs::path dest;
    std::string sha1;
};

json load_or_fetch_manifest(const LauncherPaths& paths) {
    fs::path cache = paths.meta_dir / "version_manifest_v2.json";
    auto r = plat::http_request("GET", MANIFEST_URL);
    if (r.error.empty() && r.status >= 200 && r.status < 300) {
        try {
            json j = json::parse(r.body);
            std::ofstream ofs(cache);
            ofs << r.body;
            return j;
        } catch (...) {}
    }
    if (fs::exists(cache)) {
        std::ifstream ifs(cache);
        return json::parse(ifs);
    }
    throw std::runtime_error("Failed fetching Minecraft version manifest (check internet connection)");
}

json load_or_fetch_version_json(const LauncherPaths& paths, const std::string& mc_version) {
    fs::path local = paths.versions_dir / mc_version / (mc_version + ".json");
    if (fs::exists(local)) {
        try {
            std::ifstream ifs(local);
            return json::parse(ifs);
        } catch (...) {}
    }
    json manifest = load_or_fetch_manifest(paths);
    std::string url;
    if (manifest.contains("versions") && manifest["versions"].is_array()) {
        for (const auto& v : manifest["versions"]) {
            if (v.value("id", "") == mc_version) {
                url = v.value("url", "");
                break;
            }
        }
    }
    if (url.empty()) throw std::runtime_error("Minecraft version " + mc_version + " not found");
    auto r = plat::http_request("GET", url);
    if (!r.error.empty() || r.status < 200 || r.status >= 300) {
        throw std::runtime_error("Failed downloading version JSON for " + mc_version);
    }
    json j = json::parse(r.body);
    std::error_code ec;
    fs::create_directories(local.parent_path(), ec);
    std::ofstream ofs(local);
    ofs << r.body;
    return j;
}

const char* current_mojang_os() {
#ifdef _WIN32
    return "windows";
#elif defined(__APPLE__)
    return "osx";
#else
    return "linux";
#endif
}

bool arch_matches(const std::string& a) {
#if defined(__aarch64__) || defined(_M_ARM64)
    if (a == "arm64" || a == "aarch64") return true;
    if (a == "x86" || a == "x86_64" || a == "amd64") return false;
#else
    if (a == "x86_64" || a == "amd64") return true;
    if (a == "arm64" || a == "aarch64" || a == "x86") return false;
#endif
    return true;
}

bool rules_allow(const json& obj) {
    if (!obj.contains("rules") || !obj["rules"].is_array() || obj["rules"].empty()) return true;
    bool allowed = false;
    for (const auto& rule : obj["rules"]) {
        if (rule.contains("features")) continue;
        std::string action = rule.value("action", "allow");
        bool matches = true;
        if (rule.contains("os") && rule["os"].is_object()) {
            const auto& os = rule["os"];
            if (os.contains("name") && os["name"].get<std::string>() != current_mojang_os()) matches = false;
            if (os.contains("arch") && !arch_matches(os["arch"].get<std::string>())) matches = false;
        }
        if (matches) allowed = (action == "allow");
    }
    return allowed;
}

std::string substitute_vars(std::string s, const std::map<std::string, std::string>& vars) {
    for (const auto& [k, v] : vars) {
        std::string needle = "${" + k + "}";
        size_t pos = 0;
        while ((pos = s.find(needle, pos)) != std::string::npos) {
            s.replace(pos, needle.size(), v);
            pos += v.size();
        }
    }
    return s;
}

std::vector<std::string> collect_args(const json& node, const std::map<std::string, std::string>& vars) {
    std::vector<std::string> out;
    if (!node.is_array()) return out;
    for (const auto& item : node) {
        if (item.is_string()) {
            out.push_back(substitute_vars(item.get<std::string>(), vars));
        } else if (item.is_object()) {
            if (!rules_allow(item)) continue;
            if (item.contains("value")) {
                const auto& val = item["value"];
                if (val.is_string()) out.push_back(substitute_vars(val.get<std::string>(), vars));
                else if (val.is_array()) {
                    for (const auto& x : val) {
                        if (x.is_string()) out.push_back(substitute_vars(x.get<std::string>(), vars));
                    }
                }
            }
        }
    }
    return out;
}

std::string maven_name_to_path(const std::string& name) {
    std::string coords = name;
    std::string ext = "jar";
    size_t at = coords.find('@');
    if (at != std::string::npos) {
        ext = coords.substr(at + 1);
        coords = coords.substr(0, at);
    }
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= coords.size()) {
        size_t c = coords.find(':', start);
        parts.push_back((c == std::string::npos) ? coords.substr(start) : coords.substr(start, c - start));
        if (c == std::string::npos) break;
        start = c + 1;
    }
    if (parts.size() < 3) return "";
    std::string grp = parts[0];
    std::replace(grp.begin(), grp.end(), '.', '/');
    std::string fn = (parts.size() >= 4)
        ? (parts[1] + "-" + parts[2] + "-" + parts[3] + "." + ext)
        : (parts[1] + "-" + parts[2] + "." + ext);
    return grp + "/" + parts[1] + "/" + parts[2] + "/" + fn;
}

std::string maven_dedup_key(const std::string& name) {
    std::string coords = name.substr(0, name.find('@'));
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= coords.size()) {
        size_t c = coords.find(':', start);
        parts.push_back((c == std::string::npos) ? coords.substr(start) : coords.substr(start, c - start));
        if (c == std::string::npos) break;
        start = c + 1;
    }
    if (parts.size() >= 4) return parts[0] + ":" + parts[1] + ":" + parts[3];
    if (parts.size() >= 2) return parts[0] + ":" + parts[1];
    return "";
}

bool file_valid(const fs::path& p, const std::string& expected_sha1) {
    if (!fs::exists(p)) return false;
    if (expected_sha1.empty()) return true;
    std::string actual = plat::sha1_file_hex(p);
    std::string exp = expected_sha1;
    std::transform(exp.begin(), exp.end(), exp.begin(), ::tolower);
    return actual == exp;
}

void run_parallel_downloads(const std::vector<DownloadTask>& tasks,
                            const std::function<void(size_t done, size_t total)>& on_tick) {
    if (tasks.empty()) return;
    std::atomic<size_t> next_idx{0};
    std::atomic<size_t> completed{0};
    std::mutex err_mu;
    std::string first_err;
    size_t n_threads = (std::min)((size_t)10, tasks.size());
    std::vector<std::thread> workers;
    for (size_t t = 0; t < n_threads; ++t) {
        workers.emplace_back([&]() {
            while (true) {
                {
                    std::lock_guard<std::mutex> lk(err_mu);
                    if (!first_err.empty()) return;
                }
                size_t i = next_idx.fetch_add(1);
                if (i >= tasks.size()) return;
                const auto& task = tasks[i];
                std::string err;
                bool ok = plat::http_download_file(task.url, task.dest, err);
                if (ok && !task.sha1.empty() && !file_valid(task.dest, task.sha1)) {
                    ok = false;
                    err = "SHA-1 mismatch for " + task.url;
                }
                if (!ok) {
                    std::lock_guard<std::mutex> lk(err_mu);
                    if (first_err.empty()) first_err = err;
                    return;
                }
                size_t done = completed.fetch_add(1) + 1;
                if (on_tick && (done % 12 == 0 || done == tasks.size())) {
                    on_tick(done, tasks.size());
                }
            }
        });
    }
    for (auto& w : workers) w.join();
    if (!first_err.empty()) throw std::runtime_error(first_err);
}

void spawn_screenshot_watcher(fs::path shots_dir, std::shared_ptr<std::atomic<bool>> alive,
                              std::function<void(const std::string&)> on_copied) {
    std::thread([shots_dir, alive, on_copied]() {
        std::set<std::string> known;
        std::error_code ec;
        if (fs::exists(shots_dir, ec)) {
            for (const auto& e : fs::directory_iterator(shots_dir, ec)) {
                known.insert(e.path().filename().string());
            }
        }
        while (alive->load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(900));
            if (!alive->load()) break;
            if (!fs::exists(shots_dir, ec)) continue;
            for (const auto& e : fs::directory_iterator(shots_dir, ec)) {
                if (!e.is_regular_file()) continue;
                std::string fn = e.path().filename().string();
                if (known.count(fn)) continue;
                std::string ext = e.path().extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                if (ext != ".png") continue;
                known.insert(fn);
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
                if (plat::copy_png_to_clipboard(e.path()) && on_copied) {
                    on_copied(fn);
                }
            }
        }
    }).detach();
}

} // namespace

std::vector<VersionSummary> fetch_versions(const LauncherPaths& paths, bool include_snapshots) {
    json manifest = load_or_fetch_manifest(paths);
    std::vector<VersionSummary> out;
    if (manifest.contains("versions") && manifest["versions"].is_array()) {
        for (const auto& v : manifest["versions"]) {
            std::string t = v.value("type", "");
            if (!include_snapshots && t != "release") continue;
            out.push_back({v.value("id", ""), t, v.value("releaseTime", "")});
        }
    }
    return out;
}

std::shared_ptr<plat::ManagedProcess> launch_instance(
    const LauncherPaths& paths,
    const Instance& instance,
    const Account& account,
    const LauncherSettings& settings,
    const LaunchCallbacks& cb,
    const LocalSkinConfig& local_skin
) {
    auto prog = [&](const std::string& stage, const std::string& msg, float pct) {
        if (cb.on_progress) cb.on_progress(stage, msg, pct);
    };

    prog("prepare", "Preparing instance...", 3.0f);
    fs::path mc_dir = paths.ensure_instance_dirs(instance.id);
    fs::path natives_dir = paths.instance_natives_dir(instance.id);

    // 1. Fetch Vanilla version JSON
    prog("manifest", "Loading Minecraft " + instance.mc_version + " metadata...", 5.0f);
    json vanilla = load_or_fetch_version_json(paths, instance.mc_version);

    uint32_t req_java = java::recommended_major(instance.mc_version);
    if (vanilla.contains("javaVersion") && vanilla["javaVersion"].contains("majorVersion")) {
        req_java = vanilla["javaVersion"]["majorVersion"].get<uint32_t>();
    }

    // 2. Ensure compatible portable Java runtime
    std::optional<std::string> explicit_java = (instance.java_path && !instance.java_path->empty())
        ? instance.java_path
        : settings.default_java_path;
    std::string java_path = java::ensure_java_for_version(
        paths, req_java, explicit_java, settings.auto_download_java,
        [&](const std::string& msg, float pct) { prog("java", msg, pct); }
    );

    // 3. Resolve Mod Loader profile
    prog("loader", "Resolving " + instance.loader + " profile...", 26.0f);
    auto loader_json = loaders::resolve_profile(paths, java_path, instance.loader, instance.mc_version, instance.loader_version);

    // 4. Client JAR
    fs::path client_jar = paths.versions_dir / instance.mc_version / (instance.mc_version + ".jar");
    std::vector<DownloadTask> dl_tasks;
    if (vanilla.contains("downloads") && vanilla["downloads"].contains("client")) {
        const auto& c = vanilla["downloads"]["client"];
        std::string url = c.value("url", "");
        std::string sha1 = c.value("sha1", "");
        if (!url.empty() && !file_valid(client_jar, sha1)) {
            dl_tasks.push_back({url, client_jar, sha1});
        }
    }

    // 5. Libraries (loader first so overrides win)
    std::vector<fs::path> classpath;
    std::set<std::string> seen_libs;
    std::vector<std::pair<fs::path, std::vector<std::string>>> natives_to_extract;

    auto process_libs = [&](const json& arr) {
        if (!arr.is_array()) return;
        for (const auto& lib : arr) {
            if (!rules_allow(lib)) continue;
            std::string name = lib.value("name", "");
            std::string dedup = maven_dedup_key(name);

            if (lib.contains("downloads") && lib["downloads"].contains("artifact")) {
                const auto& art = lib["downloads"]["artifact"];
                std::string rel = art.value("path", "");
                std::string url = art.value("url", "");
                std::string sha1 = art.value("sha1", "");
                if (!rel.empty() && !url.empty()) {
                    fs::path dest = paths.libraries_dir / fs::path(rel);
                    if (!file_valid(dest, sha1)) dl_tasks.push_back({url, dest, sha1});
                    if (dedup.empty() || seen_libs.insert(dedup).second) classpath.push_back(dest);
                }
            } else if (!name.empty()) {
                std::string rel = maven_name_to_path(name);
                if (!rel.empty()) {
                    fs::path dest = paths.libraries_dir / fs::path(rel);
                    std::string base = lib.value("url", "https://libraries.minecraft.net/");
                    while (!base.empty() && base.back() == '/') base.pop_back();
                    std::string url = base + "/" + rel;
                    std::string sha1 = lib.value("sha1", "");
                    if (!file_valid(dest, sha1)) dl_tasks.push_back({url, dest, sha1});
                    if (dedup.empty() || seen_libs.insert(dedup).second) classpath.push_back(dest);
                }
            }

            // Legacy natives
            if (lib.contains("natives") && lib["natives"].is_object()) {
                const char* os_key = current_mojang_os();
                if (lib["natives"].contains(os_key)) {
                    std::string cls = lib["natives"][os_key].get<std::string>();
                    size_t ap = cls.find("${arch}");
                    if (ap != std::string::npos) cls.replace(ap, 7, "64");
                    if (lib.contains("downloads") && lib["downloads"].contains("classifiers") &&
                        lib["downloads"]["classifiers"].contains(cls)) {
                        const auto& nc = lib["downloads"]["classifiers"][cls];
                        std::string rel = nc.value("path", "");
                        std::string url = nc.value("url", "");
                        std::string sha1 = nc.value("sha1", "");
                        if (!rel.empty() && !url.empty()) {
                            fs::path dest = paths.libraries_dir / fs::path(rel);
                            if (!file_valid(dest, sha1)) dl_tasks.push_back({url, dest, sha1});
                            std::vector<std::string> ex = {"META-INF/"};
                            if (lib.contains("extract") && lib["extract"].contains("exclude")) {
                                for (const auto& e : lib["extract"]["exclude"]) {
                                    if (e.is_string()) ex.push_back(e.get<std::string>());
                                }
                            }
                            natives_to_extract.emplace_back(dest, ex);
                        }
                    }
                }
            }
        }
    };

    if (loader_json && loader_json->contains("libraries")) process_libs((*loader_json)["libraries"]);
    if (vanilla.contains("libraries")) process_libs(vanilla["libraries"]);
    classpath.push_back(client_jar);

    // 6. Assets
    prog("assets", "Checking Minecraft assets...", 30.0f);
    std::string asset_idx_id = vanilla.contains("assetIndex")
        ? vanilla["assetIndex"].value("id", "legacy")
        : vanilla.value("assets", "legacy");
    if (vanilla.contains("assetIndex")) {
        std::string ai_url = vanilla["assetIndex"].value("url", "");
        fs::path ai_path = paths.assets_dir / "indexes" / (asset_idx_id + ".json");
        if (!fs::exists(ai_path) && !ai_url.empty()) {
            std::string err;
            plat::http_download_file(ai_url, ai_path, err);
        }
        if (fs::exists(ai_path)) {
            std::ifstream ifs(ai_path);
            json idx = json::parse(ifs);
            if (idx.contains("objects") && idx["objects"].is_object()) {
                for (const auto& [k, obj] : idx["objects"].items()) {
                    std::string hash = obj.value("hash", "");
                    if (hash.size() >= 2) {
                        std::string pre = hash.substr(0, 2);
                        fs::path dest = paths.assets_dir / "objects" / pre / hash;
                        if (!fs::exists(dest)) {
                            dl_tasks.push_back({"https://resources.download.minecraft.net/" + pre + "/" + hash, dest, hash});
                        }
                    }
                }
            }
        }
    }

    // 7. Execute parallel SHA-1 downloads
    if (!dl_tasks.empty()) {
        prog("downloading", "Downloading " + std::to_string(dl_tasks.size()) + " game files...", 34.0f);
        run_parallel_downloads(dl_tasks, [&](size_t done, size_t total) {
            float pct = 34.0f + ((float)done / (float)total) * 52.0f;
            prog("downloading", "Downloaded " + std::to_string(done) + "/" + std::to_string(total) + " files", pct);
        });
    }

    // 8. Extract legacy natives
    if (!natives_to_extract.empty()) {
        prog("natives", "Extracting native libraries...", 88.0f);
        for (const auto& [jar, ex] : natives_to_extract) {
            std::string zerr;
            if (fs::exists(jar)) plat::extract_zip(jar, natives_dir, ex, zerr);
        }
    }

    // 9. Authlib-injector for Ely.by / Custom Authlib / Local Offline Skin
    std::string authlib_arg;
    std::string authlib_prefetched;
    std::string skin_agent_arg;
    if (account.kind == "elyby" || account.kind == "authlib") {
        prog("auth", "Preparing authlib-injector...", 91.0f);
        fs::path agent_jar = accounts::ensure_authlib_injector(paths);
        std::string srv = (account.kind == "elyby")
            ? "https://authserver.ely.by/api/authlib-injector"
            : account.auth_server_url.value_or("https://authserver.ely.by/api/authlib-injector");
        authlib_arg = "-javaagent:" + agent_jar.string() + "=" + srv;
    } else if (account.kind == "offline" && !local_skin.api_url.empty()) {
        prog("auth", "Preparing local skin injector...", 91.0f);
        fs::path agent_jar = accounts::ensure_authlib_injector(paths);
        authlib_arg = "-javaagent:" + agent_jar.string() + "=" + local_skin.api_url;
        authlib_prefetched = local_skin.prefetched_b64;

        // Extract embedded TarnSkinAgent so offline skins also render on online-mode=false multiplayer servers
        if (!local_skin.textures_value.empty()) {
            fs::path tarn_agent = paths.authlib_dir / "tarn-skin-agent.jar";
            std::error_code ec;
            bool need_write = !fs::exists(tarn_agent, ec) || fs::file_size(tarn_agent, ec) != tarn::kSkinAgentJarSize;
            if (!need_write) {
                std::ifstream ifs(tarn_agent, std::ios::binary);
                std::vector<unsigned char> existing(tarn::kSkinAgentJarSize);
                if (!ifs || !ifs.read(reinterpret_cast<char*>(existing.data()), (std::streamsize)tarn::kSkinAgentJarSize) ||
                    std::memcmp(existing.data(), tarn::kSkinAgentJarBytes, tarn::kSkinAgentJarSize) != 0) {
                    need_write = true;
                }
            }
            if (need_write) {
                std::ofstream ofs(tarn_agent, std::ios::binary | std::ios::trunc);
                if (ofs) {
                    ofs.write(reinterpret_cast<const char*>(tarn::kSkinAgentJarBytes), (std::streamsize)tarn::kSkinAgentJarSize);
                }
            }
            if (fs::exists(tarn_agent, ec)) {
                skin_agent_arg = "-javaagent:" + tarn_agent.string();
            }
        }
    }

    // 10. Assemble JVM & Game arguments
    prog("launching", "Starting Minecraft with Java " + std::to_string(req_java) + "...", 95.0f);
    std::string main_class;
    if (loader_json && loader_json->contains("mainClass")) main_class = (*loader_json)["mainClass"].get<std::string>();
    else main_class = vanilla.value("mainClass", "net.minecraft.client.main.Main");

    std::string cp_sep =
#ifdef _WIN32
        ";";
#else
        ":";
#endif
    std::string cp_str;
    for (size_t i = 0; i < classpath.size(); ++i) {
        if (i > 0) cp_str += cp_sep;
        cp_str += classpath[i].string();
    }

    uint32_t mem = (std::max)(512u, instance.memory_mb.value_or(settings.default_memory_mb));
    uint32_t min_mem = std::clamp(mem / 2, 512u, 2048u);

    std::string clean_uuid = account.uuid;
    clean_uuid.erase(std::remove(clean_uuid.begin(), clean_uuid.end(), '-'), clean_uuid.end());

    std::map<std::string, std::string> vars = {
        {"auth_player_name", account.username},
        {"version_name", instance.mc_version},
        {"game_directory", mc_dir.string()},
        {"assets_root", paths.assets_dir.string()},
        {"assets_index_name", asset_idx_id},
        {"auth_uuid", clean_uuid},
        {"auth_access_token", account.access_token.value_or("0")},
        {"clientid", "Tarn"},
        {"auth_xuid", "0"},
        {"user_type", account.kind == "microsoft" ? "msa" : "mojang"},
        {"user_properties", "{}"},
        {"version_type", vanilla.value("type", "release")},
        {"natives_directory", natives_dir.string()},
        {"launcher_name", "Tarn"},
        {"launcher_version", "2.2.0"},
        {"classpath", cp_str},
        {"classpath_separator", cp_sep},
        {"library_directory", paths.libraries_dir.string()},
    };

    std::vector<std::string> args;
#ifdef __APPLE__
    args.push_back("-XstartOnFirstThread");
#endif
    args.push_back("-Xms" + std::to_string(min_mem) + "M");
    args.push_back("-Xmx" + std::to_string(mem) + "M");

    std::string extra_jvm = (instance.jvm_args && !instance.jvm_args->empty())
        ? *instance.jvm_args : settings.default_jvm_args;
    std::istringstream iss(extra_jvm);
    std::string tok;
    while (iss >> tok) args.push_back(tok);

    if (!authlib_arg.empty()) {
        args.push_back(authlib_arg);
        if (!authlib_prefetched.empty()) {
            args.push_back("-Dauthlibinjector.yggdrasil.prefetched=" + authlib_prefetched);
        }
        if (settings.hide_authlib_server_name || account.kind == "offline") {
            args.push_back("-Dauthlibinjector.noShowServerName");
        }
    }
    if (!skin_agent_arg.empty()) {
        args.push_back(skin_agent_arg);
        args.push_back("-Dtarn.skin.uuid=" + clean_uuid);
        args.push_back("-Dtarn.skin.name=" + account.username);
        args.push_back("-Dtarn.skin.value=" + local_skin.textures_value);
        if (!local_skin.textures_signature.empty()) {
            args.push_back("-Dtarn.skin.signature=" + local_skin.textures_signature);
        }
    }

    std::vector<std::string> prof_jvm;
    if (vanilla.contains("arguments") && vanilla["arguments"].contains("jvm")) {
        auto v = collect_args(vanilla["arguments"]["jvm"], vars);
        prof_jvm.insert(prof_jvm.end(), v.begin(), v.end());
    }
    if (loader_json && loader_json->contains("arguments") && (*loader_json)["arguments"].contains("jvm")) {
        auto v = collect_args((*loader_json)["arguments"]["jvm"], vars);
        prof_jvm.insert(prof_jvm.end(), v.begin(), v.end());
    }
    if (prof_jvm.empty()) {
        prof_jvm.push_back("-Djava.library.path=" + natives_dir.string());
        prof_jvm.push_back("-cp");
        prof_jvm.push_back(cp_str);
    } else if (std::find(prof_jvm.begin(), prof_jvm.end(), "-cp") == prof_jvm.end() &&
               std::find(prof_jvm.begin(), prof_jvm.end(), "-classpath") == prof_jvm.end()) {
        prof_jvm.push_back("-cp");
        prof_jvm.push_back(cp_str);
    }
    args.insert(args.end(), prof_jvm.begin(), prof_jvm.end());
    args.push_back(main_class);

    if (vanilla.contains("arguments") && vanilla["arguments"].contains("game")) {
        auto g = collect_args(vanilla["arguments"]["game"], vars);
        args.insert(args.end(), g.begin(), g.end());
    } else if (vanilla.contains("minecraftArguments") && vanilla["minecraftArguments"].is_string()) {
        std::istringstream gss(vanilla["minecraftArguments"].get<std::string>());
        while (gss >> tok) args.push_back(substitute_vars(tok, vars));
    }
    if (loader_json && loader_json->contains("arguments") && (*loader_json)["arguments"].contains("game")) {
        auto g = collect_args((*loader_json)["arguments"]["game"], vars);
        args.insert(args.end(), g.begin(), g.end());
    }

    auto proc = std::make_shared<plat::ManagedProcess>();
    auto started = std::chrono::steady_clock::now();
    auto watcher_alive = std::make_shared<std::atomic<bool>>(true);

    if (settings.auto_copy_screenshots) {
        spawn_screenshot_watcher(mc_dir / "screenshots", watcher_alive, cb.on_screenshot_copied);
    }

    std::string err;
    bool ok = proc->start(
        java_path, args, mc_dir,
        cb.on_log,
        [started, watcher_alive, on_exit = cb.on_exit](int code) {
            watcher_alive->store(false);
            uint64_t secs = (uint64_t)std::chrono::duration_cast<std::chrono::seconds>(
                                std::chrono::steady_clock::now() - started).count();
            if (on_exit) on_exit(code, secs);
        },
        err
    );
    if (!ok) {
        watcher_alive->store(false);
        throw std::runtime_error(err);
    }

    prog("running", "Minecraft is running", 100.0f);
    return proc;
}

} // namespace tarn::mc
