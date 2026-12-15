#include "java.hpp"
#include "platform.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <stdexcept>

namespace tarn::java {

namespace {

std::string java_exe_name() {
#ifdef _WIN32
    return "java.exe";
#else
    return "java";
#endif
}

uint32_t parse_major(const std::string& ver) {
    size_t dot = ver.find('.');
    std::string first = (dot == std::string::npos) ? ver : ver.substr(0, dot);
    size_t cut = first.find_first_of("-_+");
    if (cut != std::string::npos) first = first.substr(0, cut);
    uint32_t n = 0;
    try { n = (uint32_t)std::stoul(first); } catch (...) { return 0; }
    if (n == 1 && dot != std::string::npos) {
        size_t dot2 = ver.find('.', dot + 1);
        std::string second = (dot2 == std::string::npos) ? ver.substr(dot + 1) : ver.substr(dot + 1, dot2 - dot - 1);
        try { return (uint32_t)std::stoul(second); } catch (...) { return 8; }
    }
    return n;
}

void scan_parent(const fs::path& parent, std::vector<std::pair<fs::path, bool>>& out, bool portable) {
    std::error_code ec;
    if (!fs::exists(parent, ec)) return;
    for (const auto& entry : fs::directory_iterator(parent, ec)) {
        if (!entry.is_directory()) continue;
        fs::path b = entry.path() / "bin" / java_exe_name();
        if (fs::exists(b, ec)) out.emplace_back(b, portable);
#ifdef __APPLE__
        fs::path mb = entry.path() / "Contents/Home/bin/java";
        if (fs::exists(mb, ec)) out.emplace_back(mb, portable);
#endif
    }
}

void scan_portable(const fs::path& rdir, std::vector<std::pair<fs::path, bool>>& out) {
    std::error_code ec;
    if (!fs::exists(rdir, ec)) return;
    for (const auto& entry : fs::directory_iterator(rdir, ec)) {
        if (!entry.is_directory()) continue;
        fs::path direct = entry.path() / "bin" / java_exe_name();
        if (fs::exists(direct, ec)) out.emplace_back(direct, true);
        scan_parent(entry.path(), out, true);
    }
}

} // namespace

std::optional<JavaInstallation> probe_java(const fs::path& exe_path, bool portable) {
    std::error_code ec;
    if (!fs::exists(exe_path, ec)) return std::nullopt;
    auto res = plat::run_process_capture(exe_path.string(), {"-version"});
    std::string combined = res.stderr_str + "\n" + res.stdout_str;

    size_t q1 = combined.find('"');
    if (q1 == std::string::npos) return std::nullopt;
    size_t q2 = combined.find('"', q1 + 1);
    if (q2 == std::string::npos) return std::nullopt;

    std::string ver = combined.substr(q1 + 1, q2 - q1 - 1);
    uint32_t major = parse_major(ver);
    if (major == 0) return std::nullopt;

    std::string low = combined;
    std::transform(low.begin(), low.end(), low.begin(), ::tolower);
    std::string vendor = "Java";
    if (low.find("temurin") != std::string::npos || low.find("adoptium") != std::string::npos) vendor = "Eclipse Temurin";
    else if (low.find("zulu") != std::string::npos) vendor = "Azul Zulu";
    else if (low.find("microsoft") != std::string::npos) vendor = "Microsoft OpenJDK";
    else if (low.find("corretto") != std::string::npos) vendor = "Amazon Corretto";
    else if (low.find("openjdk") != std::string::npos) vendor = "OpenJDK";

    return JavaInstallation{exe_path.string(), ver, major, vendor, portable};
}

std::vector<JavaInstallation> detect_installations(const fs::path* runtimes_dir) {
    std::vector<std::pair<fs::path, bool>> cands;
    if (runtimes_dir) scan_portable(*runtimes_dir, cands);

    if (const char* jh = std::getenv("JAVA_HOME"); jh && *jh) {
        cands.emplace_back(fs::path(jh) / "bin" / java_exe_name(), false);
    }
    if (const char* path_env = std::getenv("PATH"); path_env && *path_env) {
        std::string s(path_env);
        char sep =
#ifdef _WIN32
            ';';
#else
            ':';
#endif
        size_t start = 0;
        while (start <= s.size()) {
            size_t end = s.find(sep, start);
            std::string dir = (end == std::string::npos) ? s.substr(start) : s.substr(start, end - start);
            if (!dir.empty()) {
                fs::path p = fs::path(dir) / java_exe_name();
                std::error_code ec;
                if (fs::exists(p, ec)) cands.emplace_back(p, false);
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
    }

#ifdef _WIN32
    for (const char* root : {
             R"(C:\Program Files\Java)", R"(C:\Program Files\Eclipse Adoptium)",
             R"(C:\Program Files\Zulu)", R"(C:\Program Files\Microsoft)",
             R"(C:\Program Files\BellSoft)", R"(C:\Program Files\Amazon Corretto)"}) {
        scan_parent(root, cands, false);
    }
#elif defined(__APPLE__)
    for (const char* root : {"/Library/Java/JavaVirtualMachines", "/opt/homebrew/opt", "/usr/local/opt"}) {
        scan_parent(root, cands, false);
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        scan_parent(fs::path(home) / "Library/Java/JavaVirtualMachines", cands, false);
    }
#else
    scan_parent("/usr/lib/jvm", cands, false);
#endif

    std::set<std::string> seen;
    std::vector<JavaInstallation> results;
    for (const auto& [cand, portable] : cands) {
        std::error_code ec;
        fs::path canon = fs::weakly_canonical(cand, ec);
        std::string key = canon.string();
#ifdef _WIN32
        std::transform(key.begin(), key.end(), key.begin(), ::tolower);
#endif
        if (!seen.insert(key).second) continue;
        if (auto info = probe_java(canon, portable)) {
            results.push_back(*info);
        }
    }

    std::sort(results.begin(), results.end(), [](const JavaInstallation& a, const JavaInstallation& b) {
        if (a.major != b.major) return a.major > b.major;
        if (a.portable != b.portable) return a.portable > b.portable;
        return a.path < b.path;
    });
    return results;
}

bool is_compatible(uint32_t installed_major, uint32_t required_major) {
    return required_major <= 8 ? installed_major == 8 : installed_major >= required_major;
}

uint32_t recommended_major(const std::string& mc_version) {
    std::vector<uint32_t> parts;
    size_t start = 0;
    while (start < mc_version.size()) {
        size_t dot = mc_version.find('.', start);
        std::string tok = (dot == std::string::npos) ? mc_version.substr(start) : mc_version.substr(start, dot - start);
        size_t dash = tok.find('-');
        if (dash != std::string::npos) tok = tok.substr(0, dash);
        try { parts.push_back((uint32_t)std::stoul(tok)); } catch (...) { break; }
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    if (parts.size() >= 2) {
        if (parts[0] >= 26) return 25;
        if (parts[0] == 1) {
            uint32_t minor = parts[1];
            uint32_t patch = parts.size() >= 3 ? parts[2] : 0;
            if (minor >= 21 || (minor == 20 && patch >= 5)) return 21;
            if (minor >= 17) return 17;
            return 8;
        }
    }
    return 21;
}

std::string ensure_java_for_version(
    const LauncherPaths& paths,
    uint32_t required_major,
    const std::optional<std::string>& explicit_override,
    bool auto_download,
    const std::function<void(const std::string&, float)>& on_progress
) {
    if (explicit_override && !explicit_override->empty()) {
        if (auto info = probe_java(*explicit_override, false)) {
            if (is_compatible(info->major, required_major)) return info->path;
            if (!auto_download) {
                throw std::runtime_error("Configured Java is Java " + std::to_string(info->major) +
                                         ", but Minecraft requires Java " + std::to_string(required_major));
            }
        }
    }

    auto installs = detect_installations(&paths.runtimes_dir);
    for (const auto& ji : installs) {
        if (ji.major == required_major) return ji.path;
    }
    if (required_major > 8) {
        const JavaInstallation* best = nullptr;
        for (const auto& ji : installs) {
            if (ji.major > required_major && (!best || ji.major < best->major)) best = &ji;
        }
        if (best) return best->path;
    }

    if (!auto_download) {
        throw std::runtime_error("Requires Java " + std::to_string(required_major) +
                                 ". Enable Auto-Download Java in Settings or install Eclipse Temurin Java " +
                                 std::to_string(required_major));
    }

    // Download portable Eclipse Temurin JRE
    const char* os_name =
#ifdef _WIN32
        "windows";
#elif defined(__APPLE__)
        "mac";
#else
        "linux";
#endif
    const char* arch_name =
#if defined(__aarch64__) || defined(_M_ARM64)
        "aarch64";
#else
        "x64";
#endif

    if (on_progress) on_progress("Finding portable Temurin Java " + std::to_string(required_major) + "...", 7.0f);
    std::string api = "https://api.adoptium.net/v3/assets/latest/" + std::to_string(required_major) +
                      "/hotspot?os=" + os_name + "&architecture=" + arch_name + "&image_type=jre";
    auto resp = plat::http_request("GET", api);
    if (!resp.error.empty() || resp.status < 200 || resp.status >= 300) {
        throw std::runtime_error("Failed contacting Adoptium API for Java " + std::to_string(required_major));
    }

    json assets = json::parse(resp.body);
    if (!assets.is_array() || assets.empty()) {
        throw std::runtime_error("No portable Temurin Java " + std::to_string(required_major) + " found");
    }
    const auto& pkg = assets[0]["binary"]["package"];
    std::string dl_url = pkg["link"].get<std::string>();
    std::string archive_name = pkg.value("name", "temurin-jre.zip");

    fs::path target_dir = paths.runtimes_dir / ("java-" + std::to_string(required_major));
    std::error_code ec;
    fs::remove_all(target_dir, ec);
    fs::create_directories(target_dir, ec);

    fs::path archive_path = paths.runtimes_dir / archive_name;
    uint32_t last_pct = 0;
    std::string dl_err;
    bool ok = plat::http_download_file(dl_url, archive_path, dl_err, [&](uint64_t done, uint64_t total) {
        if (total > 0 && on_progress) {
            uint32_t pct = (uint32_t)((double)done / (double)total * 100.0);
            if (pct >= last_pct + 4 || pct == 100) {
                last_pct = pct;
                char msg[128];
                std::snprintf(msg, sizeof(msg), "Downloading portable Java %u (%.1f / %.1f MB)...",
                              required_major, done / 1048576.0, total / 1048576.0);
                on_progress(msg, 8.0f + pct * 0.15f);
            }
        }
    });
    if (!ok) throw std::runtime_error("Failed downloading Java " + std::to_string(required_major) + ": " + dl_err);

    if (on_progress) on_progress("Extracting portable Java " + std::to_string(required_major) + "...", 24.0f);
    if (archive_name.size() >= 4 && archive_name.substr(archive_name.size() - 4) == ".zip") {
        std::string zerr;
        if (!plat::extract_zip(archive_path, target_dir, {}, zerr)) {
            throw std::runtime_error(zerr);
        }
    } else {
        auto r = plat::run_process_capture("tar", {"-xzf", archive_path.string(), "-C", target_dir.string()});
        if (r.exit_code != 0) throw std::runtime_error("tar extraction failed for Java " + std::to_string(required_major));
    }
    fs::remove(archive_path, ec);

    std::vector<std::pair<fs::path, bool>> found;
    scan_portable(paths.runtimes_dir, found);
    for (const auto& [cand, _] : found) {
        if (auto info = probe_java(cand, true)) {
            if (is_compatible(info->major, required_major)) return info->path;
        }
    }
    throw std::runtime_error("Extracted Java " + std::to_string(required_major) + " but java executable not found");
}

} // namespace tarn::java
