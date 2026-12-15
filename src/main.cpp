#include "accounts.hpp"
#include "java.hpp"
#include "loaders.hpp"
#include "minecraft.hpp"
#include "models.hpp"
#include "modrinth.hpp"
#include "platform.hpp"
#include "servers.hpp"
#include "skins.hpp"
#include "storage.hpp"
#include "tunnel.hpp"
#include "ui_bundle.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>
#include <dwmapi.h>
#endif

#include "../third_party/webview/webview/webview.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace tarn {

namespace fs = std::filesystem;

static std::string path_to_utf8(const fs::path& p) {
    auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

struct AppContext {
    LauncherPaths paths;
    std::mutex data_mu;
    AppStateData data;

    std::mutex proc_mu;
    std::map<std::string, std::shared_ptr<plat::ManagedProcess>> running_instances;
    std::map<std::string, std::shared_ptr<plat::ManagedProcess>> running_servers;

    std::mutex skin_stage_mu;
    std::string staged_skin_token;
    std::vector<uint8_t> staged_skin_bytes;

    PublicTunnel tunnel;
    skins::LocalSkinServer local_skin_server;
    webview::webview* wv = nullptr;
    std::atomic<bool> shutting_down{false};

    void emit(const std::string& event_name, const json& payload) {
        if (shutting_down.load() || !wv) return;
        std::string js = "window.__tarnDispatchEvent(" +
            json(event_name).dump(-1, ' ', true, json::error_handler_t::replace) + "," +
            payload.dump(-1, ' ', true, json::error_handler_t::replace) + ");";
        wv->dispatch([this, js]() {
            if (!shutting_down.load() && wv) wv->eval(js);
        });
    }

    void ensure_modded(const std::string& instance_id) {
        std::lock_guard<std::mutex> lk(data_mu);
        for (const auto& inst : data.instances) {
            if (inst.id == instance_id) {
                if (inst.loader == "vanilla") {
                    throw std::runtime_error("Vanilla instances cannot load mods. Upgrade this instance to Fabric first.");
                }
                return;
            }
        }
        throw std::runtime_error("Instance not found");
    }

    json handle_command(const std::string& cmd, const json& args) {
        auto arg_str = [&](const char* k, const std::string& def = "") -> std::string {
            if (args.contains(k) && args[k].is_string()) return args[k].get<std::string>();
            return def;
        };
        auto arg_opt_str = [&](const char* k) -> std::optional<std::string> {
            if (args.contains(k) && args[k].is_string()) {
                std::string v = args[k].get<std::string>();
                if (!v.empty()) return v;
            }
            return std::nullopt;
        };

        if (cmd == "get_bootstrap") {
            AppStateData snap;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                snap = data;
            }
            json font_assets = json::array();
            for (const auto& f : snap.settings.custom_fonts) {
                std::string uri = paths.font_data_uri(f);
                if (!uri.empty()) font_assets.push_back({{"entry", f}, {"data_uri", uri}});
            }
            json bg_uri = nullptr;
            if (snap.settings.background_image) {
                std::string u = paths.media_data_uri(*snap.settings.background_image);
                if (!u.empty()) bg_uri = u;
            }
            json sb_uri = nullptr;
            if (snap.settings.sidebar_media) {
                std::string u = paths.media_data_uri(*snap.settings.sidebar_media);
                if (!u.empty()) sb_uri = u;
            }

            json custom_icons = json::object();
            for (const auto& inst : snap.instances) {
                if (inst.icon.rfind("custom:", 0) == 0) {
                    std::string fn = inst.icon.substr(7);
                    std::string u = paths.media_data_uri(fn);
                    if (!u.empty()) custom_icons[inst.icon] = u;
                }
            }

            json account_skins = json::object();
            for (const auto& acc : snap.accounts) {
                if (acc.skin_file && !acc.skin_file->empty()) {
                    std::string u = paths.skin_data_uri(*acc.skin_file);
                    if (!u.empty()) account_skins[acc.id] = u;
                }
            }

            std::vector<std::string> r_insts, r_srvs;
            {
                std::lock_guard<std::mutex> lk(proc_mu);
                for (const auto& [id, p] : running_instances) if (p && p->is_running()) r_insts.push_back(id);
                for (const auto& [id, p] : running_servers) if (p && p->is_running()) r_srvs.push_back(id);
            }
            auto ts = tunnel.status();
            json ts_j = {{"running", ts.running}, {"local_port", ts.local_port}, {"provider", ts.provider}};
            put_opt(ts_j, "public_address", ts.public_address);
            put_opt(ts_j, "claim_url", ts.claim_url);

            return json{
                {"state", snap},
                {"custom_font_assets", font_assets},
                {"background_data_uri", bg_uri},
                {"sidebar_media_data_uri", sb_uri},
                {"custom_icon_uris", custom_icons},
                {"account_skin_uris", account_skins},
                {"running_instance_ids", r_insts},
                {"running_server_ids", r_srvs},
                {"tunnel_status", ts_j},
                {"lan_ip", plat::detect_lan_ip()},
                {"data_dir", path_to_utf8(paths.root)},
                {"is_portable", paths.is_portable},
                {"platform", plat::current_os_name()}
            };
        }

        if (cmd == "save_settings") {
            auto s = args.at("settings").get<LauncherSettings>();
            std::lock_guard<std::mutex> lk(data_mu);
            data.settings = s;
            paths.save_state(data);
            return s;
        }

        if (cmd == "fetch_mc_versions") {
            bool snaps = args.value("includeSnapshots", false);
            return mc::fetch_versions(paths, snaps);
        }

        if (cmd == "fetch_loader_versions") {
            return loaders::fetch_versions(arg_str("loader", "fabric"), arg_str("mcVersion"));
        }

        if (cmd == "create_instance") {
            std::string mc_ver = arg_str("mcVersion");
            std::string name = arg_str("name");
            if (name.empty()) name = mc_ver;
            std::string loader = arg_str("loader", "vanilla");
            if (loader.empty()) loader = "vanilla";

            Instance inst;
            inst.id = plat::uuid_v4();
            inst.name = name;
            inst.mc_version = mc_ver;
            inst.loader = loader;
            inst.loader_version = arg_opt_str("loaderVersion");
            inst.icon = arg_str("icon", "block");
            inst.group = arg_str("group", "");
            if (args.contains("memoryMb") && args["memoryMb"].is_number_unsigned()) {
                inst.memory_mb = args["memoryMb"].get<uint32_t>();
            }
            inst.created_at = plat::iso8601_now();

            paths.ensure_instance_dirs(inst.id);
            {
                std::lock_guard<std::mutex> lk(data_mu);
                data.instances.insert(data.instances.begin(), inst);
                paths.save_state(data);
            }
            return inst;
        }

        if (cmd == "update_instance") {
            auto inst = args.at("instance").get<Instance>();
            std::lock_guard<std::mutex> lk(data_mu);
            for (auto& slot : data.instances) {
                if (slot.id == inst.id) {
                    slot = inst;
                    paths.save_state(data);
                    return inst;
                }
            }
            throw std::runtime_error("Instance not found");
        }

        if (cmd == "delete_instance") {
            std::string iid = arg_str("instanceId");
            {
                std::lock_guard<std::mutex> lk(data_mu);
                data.instances.erase(
                    std::remove_if(data.instances.begin(), data.instances.end(), [&](const Instance& i) { return i.id == iid; }),
                    data.instances.end()
                );
                paths.save_state(data);
            }
            std::error_code ec;
            fs::remove_all(paths.instance_root(iid), ec);
            return nullptr;
        }

        if (cmd == "convert_instance_to_fabric") {
            std::string iid = arg_str("instanceId");
            std::string mc_ver;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                for (const auto& i : data.instances) if (i.id == iid) mc_ver = i.mc_version;
            }
            if (mc_ver.empty()) throw std::runtime_error("Instance not found");
            std::optional<std::string> lver;
            try {
                auto vs = loaders::fetch_versions("fabric", mc_ver);
                if (!vs.empty()) lver = vs[0].version;
            } catch (...) {}
            std::lock_guard<std::mutex> lk(data_mu);
            for (auto& i : data.instances) {
                if (i.id == iid) {
                    i.loader = "fabric";
                    i.loader_version = lver;
                    paths.save_state(data);
                    return i;
                }
            }
            throw std::runtime_error("Instance not found");
        }

        if (cmd == "open_instance_folder") {
            fs::path mc_dir = paths.ensure_instance_dirs(arg_str("instanceId"));
            auto sub = arg_opt_str("subfolder");
            plat::open_path(sub ? (mc_dir / *sub) : mc_dir);
            return nullptr;
        }

        if (cmd == "open_data_dir") { plat::open_path(paths.root); return nullptr; }
        if (cmd == "open_mod_library_dir") { plat::open_path(paths.mod_library_dir); return nullptr; }
        if (cmd == "open_url") { plat::open_url(arg_str("url")); return nullptr; }
        if (cmd == "copy_to_clipboard") {
            if (!plat::copy_text_to_clipboard(arg_str("text"))) {
                throw std::runtime_error("Failed writing text to system clipboard");
            }
            return true;
        }

        if (cmd == "detect_java") {
            return java::detect_installations(&paths.runtimes_dir);
        }

        if (cmd == "browse_java") {
#ifdef _WIN32
            auto f = plat::pick_files_dialog("Select Java Executable", "Java Executable", {"exe"}, false);
#else
            auto f = plat::pick_files_dialog("Select Java Executable", "Java Executable", {}, false);
#endif
            return f.empty() ? json(nullptr) : json(f[0].string());
        }

        // Accounts
        if (cmd == "add_offline_account") {
            Account acc = accounts::create_offline(arg_str("username"));
            std::lock_guard<std::mutex> lk(data_mu);
            data.accounts.push_back(acc);
            data.active_account_id = acc.id;
            paths.save_state(data);
            return acc;
        }
        if (cmd == "login_elyby_account") {
            Account acc = accounts::login_elyby(arg_str("login"), arg_str("password"));
            try { skins::refresh_account_skin(paths, acc, std::nullopt); } catch (...) {}
            std::lock_guard<std::mutex> lk(data_mu);
            data.accounts.push_back(acc);
            data.active_account_id = acc.id;
            paths.save_state(data);
            return acc;
        }
        if (cmd == "login_authlib_account") {
            Account acc = accounts::login_authlib(arg_str("serverUrl"), arg_str("login"), arg_str("password"));
            try { skins::refresh_account_skin(paths, acc, std::nullopt); } catch (...) {}
            std::lock_guard<std::mutex> lk(data_mu);
            data.accounts.push_back(acc);
            data.active_account_id = acc.id;
            paths.save_state(data);
            return acc;
        }
        if (cmd == "start_msa_login") {
            auto cid = arg_opt_str("clientId");
            if (!cid) { std::lock_guard<std::mutex> lk(data_mu); cid = data.settings.msa_client_id; }
            return accounts::start_msa_device_code(cid.value_or(""));
        }
        if (cmd == "poll_msa_login") {
            auto cid = arg_opt_str("clientId");
            if (!cid) { std::lock_guard<std::mutex> lk(data_mu); cid = data.settings.msa_client_id; }
            auto acc = accounts::poll_msa_device_code(cid.value_or(""), arg_str("deviceCode"));
            if (!acc) return nullptr;
            try { skins::refresh_account_skin(paths, *acc, cid); } catch (...) {}
            std::lock_guard<std::mutex> lk(data_mu);
            data.accounts.push_back(*acc);
            data.active_account_id = acc->id;
            paths.save_state(data);
            return *acc;
        }
        if (cmd == "set_active_account") {
            std::string aid = arg_str("accountId");
            std::lock_guard<std::mutex> lk(data_mu);
            data.active_account_id = aid;
            paths.save_state(data);
            return nullptr;
        }
        if (cmd == "delete_account") {
            std::string aid = arg_str("accountId");
            std::optional<std::string> old_skin;
            std::vector<Account> acc_snap;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                for (const auto& a : data.accounts) {
                    if (a.id == aid && a.skin_file) old_skin = a.skin_file;
                }
                data.accounts.erase(
                    std::remove_if(data.accounts.begin(), data.accounts.end(), [&](const Account& a) { return a.id == aid; }),
                    data.accounts.end()
                );
                if (data.active_account_id == aid) {
                    data.active_account_id = data.accounts.empty() ? std::nullopt : std::optional<std::string>(data.accounts[0].id);
                }
                paths.save_state(data);
                acc_snap = data.accounts;
            }
            if (old_skin) {
                std::error_code ec;
                fs::remove(paths.skins_dir / *old_skin, ec);
            }
            local_skin_server.sync_accounts(paths, acc_snap);
            return nullptr;
        }

        // Skin Changer (all account types + offline/local skin injection)
        if (cmd == "pick_skin_file") {
            auto files = plat::pick_files_dialog("Choose Minecraft Skin PNG", "Minecraft Skin (PNG)", {"png"}, false);
            if (files.empty()) return nullptr;
            std::ifstream ifs(files[0], std::ios::binary);
            if (!ifs) throw std::runtime_error("Failed reading selected PNG file.");
            std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
            auto info = skins::validate_skin_png(bytes, false);
            std::string b64 = plat::base64_encode(bytes.data(), bytes.size());
            std::string tok = plat::uuid_v4();
            {
                std::lock_guard<std::mutex> lk(skin_stage_mu);
                staged_skin_token = tok;
                staged_skin_bytes = std::move(bytes);
            }
            return json{
                {"token", tok},
                {"filename", path_to_utf8(files[0].filename())},
                {"width", info.width},
                {"height", info.height},
                {"data_uri", "data:image/png;base64," + b64}
            };
        }
        if (cmd == "fetch_username_skin") {
            auto fetched = skins::fetch_skin_by_username(arg_str("username"));
            std::string b64 = plat::base64_encode(fetched.png_bytes.data(), fetched.png_bytes.size());
            std::string tok = plat::uuid_v4();
            {
                std::lock_guard<std::mutex> lk(skin_stage_mu);
                staged_skin_token = tok;
                staged_skin_bytes = std::move(fetched.png_bytes);
            }
            return json{
                {"token", tok},
                {"username", fetched.username},
                {"model", fetched.model},
                {"url", fetched.url},
                {"data_uri", "data:image/png;base64," + b64}
            };
        }
        if (cmd == "refresh_account_skin") {
            std::string aid = arg_str("accountId");
            Account acc;
            std::optional<std::string> msa_cid;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                auto it = std::find_if(data.accounts.begin(), data.accounts.end(), [&](const Account& a) { return a.id == aid; });
                if (it == data.accounts.end()) throw std::runtime_error("Account not found");
                acc = *it;
                msa_cid = data.settings.msa_client_id;
            }
            std::string uri = skins::refresh_account_skin(paths, acc, msa_cid);
            std::vector<Account> acc_snap;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                for (auto& a : data.accounts) {
                    if (a.id == aid) { a = acc; break; }
                }
                paths.save_state(data);
                acc_snap = data.accounts;
            }
            local_skin_server.sync_accounts(paths, acc_snap);
            return json{{"account", acc}, {"data_uri", uri.empty() ? json(nullptr) : json(uri)}};
        }
        if (cmd == "apply_account_skin") {
            std::string aid = arg_str("accountId");
            std::string model = arg_str("model", "classic");
            std::string pending_tok = arg_str("pendingToken");
            std::string b64_png = arg_str("base64Png");

            Account acc;
            std::optional<std::string> msa_cid;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                auto it = std::find_if(data.accounts.begin(), data.accounts.end(), [&](const Account& a) { return a.id == aid; });
                if (it == data.accounts.end()) throw std::runtime_error("Account not found");
                acc = *it;
                msa_cid = data.settings.msa_client_id;
            }

            std::vector<uint8_t> png_bytes;
            if (!pending_tok.empty()) {
                std::lock_guard<std::mutex> lk(skin_stage_mu);
                if (staged_skin_token == pending_tok && !staged_skin_bytes.empty()) {
                    png_bytes = staged_skin_bytes;
                }
            }
            if (png_bytes.empty() && !b64_png.empty()) {
                std::string raw = plat::base64_decode(b64_png);
                png_bytes.assign(raw.begin(), raw.end());
            }
            if (png_bytes.empty() && acc.skin_file && fs::exists(paths.skins_dir / *acc.skin_file)) {
                std::ifstream ifs(paths.skins_dir / *acc.skin_file, std::ios::binary);
                png_bytes.assign((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
            }
            if (png_bytes.empty()) {
                throw std::runtime_error("Choose a PNG skin file or fetch one from a username first.");
            }

            skins::apply_account_skin(paths, acc, png_bytes, model, msa_cid);
            std::vector<Account> acc_snap;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                for (auto& a : data.accounts) {
                    if (a.id == aid) { a = acc; break; }
                }
                paths.save_state(data);
                acc_snap = data.accounts;
            }
            local_skin_server.sync_accounts(paths, acc_snap);
            return json{{"account", acc}, {"applied", true}};
        }
        if (cmd == "reset_account_skin") {
            std::string aid = arg_str("accountId");
            Account acc;
            std::optional<std::string> msa_cid;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                auto it = std::find_if(data.accounts.begin(), data.accounts.end(), [&](const Account& a) { return a.id == aid; });
                if (it == data.accounts.end()) throw std::runtime_error("Account not found");
                acc = *it;
                msa_cid = data.settings.msa_client_id;
            }
            skins::reset_account_skin(paths, acc, msa_cid);
            std::vector<Account> acc_snap;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                for (auto& a : data.accounts) {
                    if (a.id == aid) { a = acc; break; }
                }
                paths.save_state(data);
                acc_snap = data.accounts;
            }
            local_skin_server.sync_accounts(paths, acc_snap);
            return json{{"account", acc}, {"data_uri", nullptr}};
        }

        // Launch & Stop
        if (cmd == "launch_instance") {
            std::string iid = arg_str("instanceId");
            {
                std::lock_guard<std::mutex> lk(proc_mu);
                if (running_instances.count(iid) && running_instances[iid]->is_running()) {
                    throw std::runtime_error("This instance is already running");
                }
            }
            Instance inst;
            Account acc;
            LauncherSettings settings;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                auto it = std::find_if(data.instances.begin(), data.instances.end(), [&](const Instance& x) { return x.id == iid; });
                if (it == data.instances.end()) throw std::runtime_error("Instance not found");
                inst = *it;
                auto ait = data.accounts.end();
                if (data.active_account_id) {
                    ait = std::find_if(data.accounts.begin(), data.accounts.end(), [&](const Account& a) { return a.id == *data.active_account_id; });
                }
                if (ait == data.accounts.end() && !data.accounts.empty()) ait = data.accounts.begin();
                if (ait == data.accounts.end()) throw std::runtime_error("Add an account first");
                acc = *ait;
                settings = data.settings;
            }

            mc::LaunchCallbacks cb;
            cb.on_progress = [this, iid](const std::string& st, const std::string& msg, float pct) {
                emit("launch-progress", {{"instance_id", iid}, {"stage", st}, {"message", msg}, {"percent", pct}});
            };
            cb.on_log = [this, iid](const std::string& stream, const std::string& line) {
                emit("game-log", {{"instance_id", iid}, {"stream", stream}, {"line", line}});
            };
            cb.on_screenshot_copied = [this, iid](const std::string& fn) {
                emit("screenshot-copied", {{"instance_id", iid}, {"filename", fn}});
            };
            cb.on_exit = [this, iid](int code, uint64_t secs) {
                {
                    std::lock_guard<std::mutex> lk(proc_mu);
                    running_instances.erase(iid);
                }
                {
                    std::lock_guard<std::mutex> lk(data_mu);
                    for (auto& i : data.instances) {
                        if (i.id == iid) {
                            i.playtime_secs += secs;
                            i.last_played = plat::iso8601_now();
                            break;
                        }
                    }
                    try { paths.save_state(data); } catch (...) {}
                }
                emit("game-exit", {{"instance_id", iid}, {"exit_code", code}, {"playtime_added_secs", secs}});
            };

            mc::LocalSkinConfig local_skin;
            if (acc.kind == "offline" && acc.skin_file && !acc.skin_file->empty() &&
                fs::exists(paths.skins_dir / *acc.skin_file)) {
                std::vector<Account> acc_snap;
                {
                    std::lock_guard<std::mutex> lk(data_mu);
                    acc_snap = data.accounts;
                }
                local_skin_server.sync_accounts(paths, acc_snap);
                local_skin.api_url = local_skin_server.ensure_started();
                local_skin.prefetched_b64 = local_skin_server.prefetched_metadata_base64();
                if (auto st = local_skin_server.signed_texture_for_account(acc)) {
                    local_skin.textures_value = st->value_b64;
                    local_skin.textures_signature = st->signature_b64;
                }
            }

            auto proc = mc::launch_instance(paths, inst, acc, settings, cb, local_skin);
            uint32_t pid = proc->pid();
            {
                std::lock_guard<std::mutex> lk(proc_mu);
                running_instances[iid] = proc;
            }
            return pid;
        }

        if (cmd == "stop_instance") {
            std::string iid = arg_str("instanceId");
            std::shared_ptr<plat::ManagedProcess> p;
            {
                std::lock_guard<std::mutex> lk(proc_mu);
                auto it = running_instances.find(iid);
                if (it != running_instances.end()) p = it->second;
            }
            if (p) p->kill();
            return nullptr;
        }

        // Modrinth & Shared Mod Library
        if (cmd == "search_modrinth") {
            return modrinth::search(
                arg_str("query"), arg_str("projectType", "mod"),
                arg_opt_str("mcVersion"), arg_opt_str("loader"),
                arg_str("index", "relevance"),
                args.value("offset", 0u), args.value("limit", 24u)
            );
        }
        if (cmd == "get_modrinth_versions") {
            return modrinth::get_project_versions(arg_str("projectId"), arg_opt_str("mcVersion"), arg_opt_str("loader"));
        }
        if (cmd == "install_modrinth_mod_smart") {
            auto apply_id = arg_opt_str("applyInstanceId");
            if (apply_id) ensure_modded(*apply_id);
            auto [entries, deps] = modrinth::download_mod_with_dependencies(
                paths, arg_str("projectId"), arg_str("projectTitle"),
                arg_opt_str("mcVersion"), arg_opt_str("loader"), apply_id
            );
            std::string main_name = entries.empty() ? arg_str("projectTitle") : entries[0].title;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                for (const auto& e : entries) {
                    auto it = std::find_if(data.shared_mods.begin(), data.shared_mods.end(),
                                           [&](const SharedMod& m) { return m.filename == e.filename; });
                    if (it != data.shared_mods.end()) *it = e;
                    else data.shared_mods.insert(data.shared_mods.begin(), e);
                }
                paths.save_state(data);
            }
            json res = {{"main_mod", main_name}, {"dependencies", deps}};
            put_opt(res, "applied_to_instance", apply_id);
            return res;
        }
        if (cmd == "install_modrinth_item") {
            return modrinth::install_asset_file(paths, arg_str("instanceId"), arg_str("projectType"),
                                                arg_str("downloadUrl"), arg_str("filename"));
        }
        if (cmd == "install_modpack") {
            Instance inst = modrinth::install_modpack(paths, arg_str("packTitle"), arg_str("mrpackUrl"));
            std::lock_guard<std::mutex> lk(data_mu);
            data.instances.insert(data.instances.begin(), inst);
            paths.save_state(data);
            return inst;
        }
        if (cmd == "import_local_mods") {
            auto apply_id = arg_opt_str("applyInstanceId");
            if (apply_id) ensure_modded(*apply_id);
            auto imported = modrinth::import_local_jars(paths, apply_id);
            if (!imported.empty()) {
                std::lock_guard<std::mutex> lk(data_mu);
                for (const auto& e : imported) {
                    auto it = std::find_if(data.shared_mods.begin(), data.shared_mods.end(),
                                           [&](const SharedMod& m) { return m.filename == e.filename; });
                    if (it != data.shared_mods.end()) *it = e;
                    else data.shared_mods.insert(data.shared_mods.begin(), e);
                }
                paths.save_state(data);
            }
            return imported;
        }
        if (cmd == "apply_shared_mod_to_instance") {
            std::string iid = arg_str("instanceId");
            ensure_modded(iid);
            modrinth::apply_shared_mod(paths, iid, arg_str("filename"));
            return nullptr;
        }
        if (cmd == "remove_shared_mod_from_instance") {
            modrinth::remove_shared_mod(paths, arg_str("instanceId"), arg_str("filename"));
            return nullptr;
        }
        if (cmd == "delete_shared_mod") {
            std::string mid = arg_str("modId");
            std::lock_guard<std::mutex> lk(data_mu);
            for (auto it = data.shared_mods.begin(); it != data.shared_mods.end(); ++it) {
                if (it->id == mid) {
                    std::error_code ec;
                    fs::remove(paths.mod_library_dir / it->filename, ec);
                    data.shared_mods.erase(it);
                    paths.save_state(data);
                    break;
                }
            }
            return nullptr;
        }
        if (cmd == "list_instance_mods") return modrinth::list_instance_mods(paths, arg_str("instanceId"));
        if (cmd == "toggle_instance_mod") return modrinth::toggle_instance_mod(paths, arg_str("instanceId"), arg_str("filename"));
        if (cmd == "delete_instance_mod") { modrinth::delete_instance_mod(paths, arg_str("instanceId"), arg_str("filename")); return nullptr; }

        // Servers & Built-in Public Address Tunnel
        if (cmd == "fetch_server_versions") return servers::fetch_versions(paths, arg_str("software", "paper"));
        if (cmd == "create_server") {
            std::string sw = arg_str("software", "paper");
            std::string ver = arg_str("mcVersion", "1.21.4");
            std::string name = arg_str("name");
            if (name.empty()) {
                std::string cap = (sw == "neoforge") ? "NeoForge" : sw;
                if (sw != "neoforge" && !cap.empty()) cap[0] = (char)std::toupper((unsigned char)cap[0]);
                name = cap + " " + ver;
            }
            ServerProfile s;
            s.id = plat::uuid_v4();
            s.name = name;
            s.software = sw;
            s.mc_version = ver;
            s.memory_mb = (std::max)(1024u, args.value("memoryMb", 2048u));
            s.port = args.value("port", (uint16_t)25565);
            s.max_players = (std::max)(1u, args.value("maxPlayers", 20u));
            s.motd = arg_str("motd", "Minecraft Server hosted with Tarn");
            s.online_mode = args.value("onlineMode", false);
            s.eula_accepted = args.value("eulaAccepted", true);
            s.created_at = plat::iso8601_now();

            std::error_code ec;
            fs::create_directories(paths.server_dir(s.id), ec);
            {
                std::lock_guard<std::mutex> lk(data_mu);
                data.servers.insert(data.servers.begin(), s);
                paths.save_state(data);
            }
            return s;
        }
        if (cmd == "delete_server") {
            std::string sid = arg_str("serverId");
            std::shared_ptr<plat::ManagedProcess> running;
            {
                std::lock_guard<std::mutex> lk(proc_mu);
                auto it = running_servers.find(sid);
                if (it != running_servers.end()) {
                    running = it->second;
                    running_servers.erase(it);
                }
            }
            if (running && running->is_running()) {
                if (!running->write_stdin("stop\n")) running->kill();
                for (int i = 0; i < 25 && running->is_running(); ++i) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
                if (running->is_running()) running->kill();
                running.reset();
            }
            {
                std::lock_guard<std::mutex> lk(data_mu);
                data.servers.erase(
                    std::remove_if(data.servers.begin(), data.servers.end(), [&](const ServerProfile& x) { return x.id == sid; }),
                    data.servers.end()
                );
                paths.save_state(data);
            }
            std::error_code ec;
            fs::remove_all(paths.server_dir(sid), ec);
            return nullptr;
        }
        if (cmd == "open_server_folder") {
            fs::path d = paths.server_dir(arg_str("serverId"));
            std::error_code ec;
            fs::create_directories(d, ec);
            plat::open_path(d);
            return nullptr;
        }
        if (cmd == "start_server") {
            std::string sid = arg_str("serverId");
            std::vector<std::string> active_sids;
            {
                std::lock_guard<std::mutex> lk(proc_mu);
                if (running_servers.count(sid) && running_servers[sid]->is_running()) {
                    throw std::runtime_error("Server is already running");
                }
                for (const auto& [id, p] : running_servers) {
                    if (p && p->is_running()) active_sids.push_back(id);
                }
            }
            ServerProfile srv;
            LauncherSettings settings;
            std::string conflicting_server_name;
            {
                std::lock_guard<std::mutex> lk(data_mu);
                auto it = std::find_if(data.servers.begin(), data.servers.end(), [&](const ServerProfile& s) { return s.id == sid; });
                if (it == data.servers.end()) throw std::runtime_error("Server not found");
                srv = *it;
                settings = data.settings;
                for (const auto& other_id : active_sids) {
                    auto oit = std::find_if(data.servers.begin(), data.servers.end(), [&](const ServerProfile& s) { return s.id == other_id; });
                    if (oit != data.servers.end() && oit->port == srv.port) {
                        conflicting_server_name = oit->name;
                        break;
                    }
                }
            }
            if (!conflicting_server_name.empty()) {
                throw std::runtime_error("Port " + std::to_string(srv.port) + " is already in use by \"" +
                                         conflicting_server_name + "\". Stop it first or change this server's port.");
            }
            if (!plat::is_tcp_port_available(srv.port)) {
                throw std::runtime_error("Port " + std::to_string(srv.port) +
                                         " is already in use by another server or application. Stop the other process or change this server's port.");
            }
            auto proc = servers::start_server(
                paths, srv, settings,
                [this, sid](const std::string& stream, const std::string& line) {
                    emit("server-log", {{"server_id", sid}, {"stream", stream}, {"line", line}});
                },
                [this, sid](int code) {
                    {
                        std::lock_guard<std::mutex> lk(proc_mu);
                        running_servers.erase(sid);
                    }
                    emit("server-exit", {{"server_id", sid}, {"exit_code", code}});
                }
            );
            uint32_t pid = proc->pid();
            {
                std::lock_guard<std::mutex> lk(proc_mu);
                running_servers[sid] = proc;
            }
            return pid;
        }
        if (cmd == "stop_server") {
            std::string sid = arg_str("serverId");
            bool force = args.value("force", false);
            std::shared_ptr<plat::ManagedProcess> p;
            {
                std::lock_guard<std::mutex> lk(proc_mu);
                auto it = running_servers.find(sid);
                if (it != running_servers.end()) p = it->second;
            }
            if (p) {
                if (!force) { if (!p->write_stdin("stop\n")) p->kill(); }
                else p->kill();
            }
            return nullptr;
        }
        if (cmd == "send_server_command") {
            std::string sid = arg_str("serverId");
            std::string line = arg_str("command") + "\n";
            std::shared_ptr<plat::ManagedProcess> p;
            {
                std::lock_guard<std::mutex> lk(proc_mu);
                auto it = running_servers.find(sid);
                if (it != running_servers.end()) p = it->second;
            }
            if (!p || !p->is_running()) throw std::runtime_error("Server is not running");
            p->write_stdin(line);
            return nullptr;
        }
        if (cmd == "start_tunnel") {
            uint16_t port = args.value("localPort", (uint16_t)25565);
            std::string provider = arg_str("provider", "playit");
            std::string relay = arg_str("relayHost", "");
            tunnel.start(port, provider, relay, paths.root, [this](const TunnelStatus& st, const std::string& line) {
                json ev = {
                    {"running", st.running},
                    {"local_port", st.local_port},
                    {"provider", st.provider},
                    {"line", line}
                };
                put_opt(ev, "public_address", st.public_address);
                put_opt(ev, "claim_url", st.claim_url);
                emit("tunnel-event", ev);
            });
            return nullptr;
        }
        if (cmd == "stop_tunnel") {
            tunnel.stop();
            return nullptr;
        }

        // Server Mods & Plugins (isolated per server, separate from client mods)
        auto get_server_profile = [&](const std::string& sid) -> ServerProfile {
            std::lock_guard<std::mutex> lk(data_mu);
            for (const auto& s : data.servers) {
                if (s.id == sid) return s;
            }
            throw std::runtime_error("Server not found");
        };
        if (cmd == "list_server_players") {
            return servers::list_known_players(paths, arg_str("serverId"));
        }
        if (cmd == "list_server_mods") {
            auto srv = get_server_profile(arg_str("serverId"));
            return servers::list_server_mods(paths, srv.id, srv.software);
        }
        if (cmd == "toggle_server_mod") {
            auto srv = get_server_profile(arg_str("serverId"));
            return servers::toggle_server_mod(paths, srv.id, srv.software, arg_str("filename"));
        }
        if (cmd == "delete_server_mod") {
            auto srv = get_server_profile(arg_str("serverId"));
            servers::delete_server_mod(paths, srv.id, srv.software, arg_str("filename"));
            return nullptr;
        }
        if (cmd == "import_local_mods_to_server") {
            auto srv = get_server_profile(arg_str("serverId"));
            return servers::import_local_server_jars(paths, srv.id, srv.software);
        }
        if (cmd == "search_server_modrinth") {
            auto srv = get_server_profile(arg_str("serverId"));
            return modrinth::search_server(
                arg_str("query"),
                srv.software,
                srv.mc_version,
                arg_str("index", "downloads"),
                args.value("offset", 0u),
                args.value("limit", 18u)
            );
        }
        if (cmd == "install_server_modrinth_mod") {
            auto srv = get_server_profile(arg_str("serverId"));
            return modrinth::install_server_mod_with_dependencies(
                paths,
                srv.id,
                srv.software,
                arg_str("projectId"),
                arg_str("projectTitle"),
                srv.mc_version
            );
        }

        // Extras & Media
        if (cmd == "random_username") return plat::random_username();

        if (cmd == "import_custom_font") {
            auto files = plat::pick_files_dialog("Choose Custom Font", "Fonts", {"ttf", "otf", "woff2", "woff"}, false);
            if (files.empty()) return nullptr;
            fs::path src = files[0];
            std::string ext = src.extension().string();
            if (!ext.empty() && ext[0] == '.') ext.erase(0, 1);
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            std::string fmt = (ext == "otf") ? "opentype" : (ext == "woff2") ? "woff2" : (ext == "woff") ? "woff" : "truetype";
            std::string name = src.stem().string();
            std::replace(name.begin(), name.end(), '_', ' ');
            std::replace(name.begin(), name.end(), '-', ' ');

            CustomFontEntry entry{plat::uuid_v4(), name, "", fmt};
            entry.filename = entry.id + "." + ext;
            fs::copy_file(src, paths.fonts_dir / entry.filename, fs::copy_options::overwrite_existing);
            {
                std::lock_guard<std::mutex> lk(data_mu);
                data.settings.custom_fonts.push_back(entry);
                data.settings.font_family = entry.name;
                paths.save_state(data);
            }
            return json{{"entry", entry}, {"data_uri", paths.font_data_uri(entry)}};
        }

        if (cmd == "remove_custom_font") {
            std::string fid = arg_str("fontId");
            std::lock_guard<std::mutex> lk(data_mu);
            for (auto it = data.settings.custom_fonts.begin(); it != data.settings.custom_fonts.end(); ++it) {
                if (it->id == fid) {
                    std::error_code ec;
                    fs::remove(paths.fonts_dir / it->filename, ec);
                    if (data.settings.font_family == it->name) data.settings.font_family = "Inter";
                    data.settings.custom_fonts.erase(it);
                    paths.save_state(data);
                    break;
                }
            }
            return nullptr;
        }

        if (cmd == "import_instance_icon") {
            auto files = plat::pick_files_dialog(
                "Choose Instance Icon",
                "Images", {"png", "jpg", "jpeg", "webp", "gif"}, false
            );
            if (files.empty()) return nullptr;
            fs::path src = files[0];
            std::string ext = src.extension().string();
            std::string fn = "ico-" + plat::uuid_v4() + ext;
            fs::copy_file(src, paths.media_dir / fn, fs::copy_options::overwrite_existing);
            return json{{"icon_key", "custom:" + fn}, {"data_uri", paths.media_data_uri(fn)}};
        }

        if (cmd == "import_background_image" || cmd == "import_sidebar_media") {
            bool is_bg = (cmd == "import_background_image");
            auto files = plat::pick_files_dialog(
                is_bg ? "Choose Wallpaper" : "Choose Sidebar Image or GIF",
                "Images", {"png", "jpg", "jpeg", "webp", "gif"}, false
            );
            if (files.empty()) return nullptr;
            fs::path src = files[0];
            std::string ext = src.extension().string();
            std::string fn = std::string(is_bg ? "bg-" : "sb-") + plat::uuid_v4() + ext;
            fs::copy_file(src, paths.media_dir / fn, fs::copy_options::overwrite_existing);
            {
                std::lock_guard<std::mutex> lk(data_mu);
                auto& slot = is_bg ? data.settings.background_image : data.settings.sidebar_media;
                if (slot) { std::error_code ec; fs::remove(paths.media_dir / *slot, ec); }
                slot = fn;
                paths.save_state(data);
            }
            return json::array({fn, paths.media_data_uri(fn)});
        }

        if (cmd == "clear_background_image" || cmd == "clear_sidebar_media") {
            bool is_bg = (cmd == "clear_background_image");
            std::lock_guard<std::mutex> lk(data_mu);
            auto& slot = is_bg ? data.settings.background_image : data.settings.sidebar_media;
            if (slot) { std::error_code ec; fs::remove(paths.media_dir / *slot, ec); slot = std::nullopt; }
            paths.save_state(data);
            return nullptr;
        }

        throw std::runtime_error("Unknown command: " + cmd);
    }
};

} // namespace tarn

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
#else
int main() {
#endif
    tarn::AppContext ctx;
    ctx.paths = tarn::LauncherPaths::init();
    ctx.data = ctx.paths.load_state();

    webview::webview w(false, nullptr);
    ctx.wv = &w;
    w.set_title("Tarn");
    w.set_size(1180, 760, WEBVIEW_HINT_NONE);
    w.set_size(900, 580, WEBVIEW_HINT_MIN);

#ifdef _WIN32
    if (auto res = w.window(); res.ok()) {
        HWND hwnd = static_cast<HWND>(res.value());
        BOOL dark = TRUE;
        DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
        if (HICON hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(1))) {
            SendMessage(hwnd, WM_SETICON, ICON_BIG, (LPARAM)hIcon);
            SendMessage(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hIcon);
        }
    }
#endif

    w.bind("tarn_invoke", [&](const std::string& seq, const std::string& req, void*) {
        std::thread([&ctx, &w, seq, req]() {
            try {
                tarn::json arr = tarn::json::parse(req);
                std::string cmd = arr.at(0).get<std::string>();
                tarn::json args = (arr.size() > 1 && arr[1].is_object()) ? arr[1] : tarn::json::object();
                tarn::json result = ctx.handle_command(cmd, args);
                if (!ctx.shutting_down.load()) {
                    w.resolve(seq, 0, result.dump(-1, ' ', true, tarn::json::error_handler_t::replace));
                }
            } catch (const std::exception& ex) {
                if (!ctx.shutting_down.load()) {
                    w.resolve(seq, 1, tarn::json(ex.what()).dump(-1, ' ', true, tarn::json::error_handler_t::replace));
                }
            } catch (...) {
                if (!ctx.shutting_down.load()) {
                    w.resolve(seq, 1, tarn::json("Unexpected internal error").dump(-1, ' ', true));
                }
            }
        }).detach();
    }, nullptr);

    w.set_html(tarn::get_embedded_ui_html());
    w.run();

    ctx.shutting_down.store(true);
    {
        std::vector<std::shared_ptr<tarn::plat::ManagedProcess>> srv_procs;
        {
            std::lock_guard<std::mutex> lk(ctx.proc_mu);
            for (auto& [_, p] : ctx.running_servers) if (p && p->is_running()) srv_procs.push_back(p);
        }
        for (auto& p : srv_procs) p->write_stdin("stop\n");
        ctx.tunnel.stop();
        ctx.local_skin_server.stop();
        for (int i = 0; i < 25; ++i) {
            bool any_alive = false;
            for (auto& p : srv_procs) if (p->is_running()) any_alive = true;
            if (!any_alive) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        for (auto& p : srv_procs) if (p->is_running()) p->kill();
        {
            std::lock_guard<std::mutex> lk(ctx.proc_mu);
            ctx.running_servers.clear();
        }
    }

#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
