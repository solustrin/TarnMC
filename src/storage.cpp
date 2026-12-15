#include "storage.hpp"
#include "platform.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>

namespace tarn {

namespace {
bool ensure_writable_dir(const fs::path& dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return false;
    fs::path probe = dir / ".write_probe";
    {
        std::ofstream ofs(probe);
        if (!ofs) return false;
        ofs << "ok";
    }
    fs::remove(probe, ec);
    return true;
}

fs::path resolve_portable_root() {
    fs::path exe = plat::current_executable_path();
    fs::path exe_dir = exe.parent_path();
#ifdef __APPLE__
    // If inside Tarn.app/Contents/MacOS/tarn, place tarn_data/ next to Tarn.app
    if (exe_dir.filename() == "MacOS" && exe_dir.parent_path().filename() == "Contents") {
        fs::path app_parent = exe_dir.parent_path().parent_path().parent_path();
        if (!app_parent.empty()) return app_parent / "tarn_data";
    }
#endif
    return exe_dir / "tarn_data";
}
} // namespace

LauncherPaths LauncherPaths::init() {
    LauncherPaths p;
    fs::path portable = resolve_portable_root();
    if (ensure_writable_dir(portable)) {
        p.root = portable;
        p.is_portable = true;
    } else {
        p.root = plat::user_data_dir() / "Tarn";
        p.is_portable = false;
    }

    p.state_file = p.root / "config.json";
    p.meta_dir = p.root / "meta";
    p.assets_dir = p.root / "assets";
    p.libraries_dir = p.root / "libraries";
    p.versions_dir = p.root / "versions";
    p.runtimes_dir = p.root / "runtimes";
    p.instances_dir = p.root / "instances";
    p.mod_library_dir = p.root / "mod_library";
    p.servers_dir = p.root / "servers";
    p.fonts_dir = p.root / "fonts";
    p.media_dir = p.root / "media";
    p.authlib_dir = p.root / "authlib";
    p.skins_dir = p.root / "skins";

    std::error_code ec;
    for (const auto* d : {&p.root, &p.meta_dir, &p.assets_dir, &p.libraries_dir,
                          &p.versions_dir, &p.runtimes_dir, &p.instances_dir,
                          &p.mod_library_dir, &p.servers_dir, &p.fonts_dir,
                          &p.media_dir, &p.authlib_dir, &p.skins_dir}) {
        fs::create_directories(*d, ec);
    }
    return p;
}

fs::path LauncherPaths::ensure_instance_dirs(const std::string& id) const {
    fs::path mc = instance_mc_dir(id);
    std::error_code ec;
    for (const char* sub : {"mods", "resourcepacks", "shaderpacks", "saves", "screenshots", "config"}) {
        fs::create_directories(mc / sub, ec);
    }
    fs::create_directories(instance_natives_dir(id), ec);
    return mc;
}

AppStateData LauncherPaths::load_state() const {
    if (!fs::exists(state_file)) return {};
    try {
        std::ifstream ifs(state_file);
        json j;
        ifs >> j;
        return j.get<AppStateData>();
    } catch (...) {
        return {};
    }
}

void LauncherPaths::save_state(const AppStateData& data) const {
    fs::path tmp = state_file;
    tmp += ".tmp";
    {
        std::ofstream ofs(tmp);
        if (!ofs) throw std::runtime_error("Failed writing config.json");
        json j = data;
        ofs << j.dump(2);
    }
    std::error_code ec;
    fs::rename(tmp, state_file, ec);
    if (ec) {
        fs::copy_file(tmp, state_file, fs::copy_options::overwrite_existing, ec);
        fs::remove(tmp, ec);
    }
}

std::string LauncherPaths::font_data_uri(const CustomFontEntry& entry) const {
    fs::path path = fonts_dir / entry.filename;
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return "";
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    std::string mime = "font/ttf";
    if (entry.format == "woff2") mime = "font/woff2";
    else if (entry.format == "woff") mime = "font/woff";
    else if (entry.format == "opentype") mime = "font/otf";
    return "data:" + mime + ";base64," + plat::base64_encode(bytes.data(), bytes.size());
}

std::string LauncherPaths::media_data_uri(const std::string& filename) const {
    fs::path path = media_dir / filename;
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return "";
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    std::string mime = "image/png";
    if (ext == ".jpg" || ext == ".jpeg") mime = "image/jpeg";
    else if (ext == ".webp") mime = "image/webp";
    else if (ext == ".gif") mime = "image/gif";
    return "data:" + mime + ";base64," + plat::base64_encode(bytes.data(), bytes.size());
}

std::string LauncherPaths::skin_data_uri(const std::string& filename) const {
    if (filename.empty()) return "";
    fs::path path = skins_dir / filename;
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return "";
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (bytes.empty()) return "";
    return "data:image/png;base64," + plat::base64_encode(bytes.data(), bytes.size());
}

void link_or_copy(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    if (fs::exists(dst, ec)) fs::remove(dst, ec);
    if (dst.has_parent_path()) fs::create_directories(dst.parent_path(), ec);
    fs::create_hard_link(src, dst, ec);
    if (!ec) return;
    ec.clear();
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) throw std::runtime_error("Failed linking/copying mod: " + ec.message());
}

std::string sanitize_filename(const std::string& name) {
    fs::path p(name);
    std::string fn = p.filename().string();
    if (fn.empty() || fn == "." || fn == "..") throw std::runtime_error("Invalid filename");
    return fn;
}

} // namespace tarn
