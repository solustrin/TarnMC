#include "accounts.hpp"
#include "platform.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <stdexcept>

namespace tarn::accounts {

namespace {

std::string format_dashed_uuid(const std::string& raw) {
    std::string c;
    for (char ch : raw) if (ch != '-') c.push_back(ch);
    if (c.size() != 32) return raw;
    return c.substr(0, 8) + "-" + c.substr(8, 4) + "-" + c.substr(12, 4) + "-" + c.substr(16, 4) + "-" + c.substr(20, 12);
}

Account login_yggdrasil(const std::string& endpoint, const std::string& auth_url,
                        const std::string& kind, const std::string& login, const std::string& password) {
    std::string ct = plat::uuid_v4();
    ct.erase(std::remove(ct.begin(), ct.end(), '-'), ct.end());
    json payload = {
        {"agent", {{"name", "Minecraft"}, {"version", 1}}},
        {"username", login},
        {"password", password},
        {"clientToken", ct},
        {"requestUser", false}
    };
    auto r = plat::http_request("POST", endpoint, payload.dump(), {{"Content-Type", "application/json"}});
    if (!r.error.empty()) throw std::runtime_error("Auth server error: " + r.error);
    json body = json::parse(r.body);
    if (r.status < 200 || r.status >= 300) {
        throw std::runtime_error(body.value("errorMessage", "Authentication failed"));
    }
    if (!body.contains("accessToken") || !body.contains("selectedProfile")) {
        throw std::runtime_error("Missing profile or token in auth response");
    }
    Account acc;
    acc.id = plat::uuid_v4();
    acc.kind = kind;
    acc.username = body["selectedProfile"]["name"].get<std::string>();
    acc.uuid = format_dashed_uuid(body["selectedProfile"]["id"].get<std::string>());
    acc.access_token = body["accessToken"].get<std::string>();
    acc.auth_server_url = auth_url;
    return acc;
}

} // namespace

Account create_offline(const std::string& username) {
    std::string trimmed = username;
    while (!trimmed.empty() && std::isspace((unsigned char)trimmed.front())) trimmed.erase(trimmed.begin());
    while (!trimmed.empty() && std::isspace((unsigned char)trimmed.back())) trimmed.pop_back();
    if (trimmed.empty() || trimmed.size() > 32) {
        throw std::runtime_error("Username must be between 1 and 32 characters");
    }
    Account acc;
    acc.id = plat::uuid_v4();
    acc.kind = "offline";
    acc.username = trimmed;
    acc.uuid = plat::offline_uuid(trimmed);
    return acc;
}

Account login_elyby(const std::string& login, const std::string& password) {
    return login_yggdrasil(
        "https://authserver.ely.by/auth/authenticate",
        "https://authserver.ely.by/api/authlib-injector",
        "elyby", login, password
    );
}

Account login_authlib(const std::string& server_url, const std::string& login, const std::string& password) {
    std::string base = server_url;
    while (!base.empty() && base.back() == '/') base.pop_back();
    if (base.rfind("http://", 0) != 0 && base.rfind("https://", 0) != 0) {
        throw std::runtime_error("Auth server URL must start with https:// or http://");
    }
    return login_yggdrasil(base + "/authserver/authenticate", base, "authlib", login, password);
}

json start_msa_device_code(const std::string& client_id) {
    if (client_id.empty()) {
        throw std::runtime_error("Microsoft login requires an Azure App Client ID. Enter it above or in Settings.");
    }
    std::string form = "client_id=" + plat::url_encode(client_id) + "&scope=" + plat::url_encode("XboxLive.signin offline_access");
    auto r = plat::http_request("POST", "https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode",
                                form, {{"Content-Type", "application/x-www-form-urlencoded"}});
    if (!r.error.empty()) throw std::runtime_error(r.error);
    json j = json::parse(r.body);
    if (r.status < 200 || r.status >= 300) {
        throw std::runtime_error(j.value("error_description", "Failed starting Microsoft login"));
    }
    return json{
        {"user_code", j.value("user_code", "")},
        {"device_code", j.value("device_code", "")},
        {"verification_uri", j.value("verification_uri", "https://microsoft.com/link")},
        {"expires_in", j.value("expires_in", 900)},
        {"interval", j.value("interval", 5)},
        {"message", j.value("message", "")}
    };
}

std::optional<Account> poll_msa_device_code(const std::string& client_id, const std::string& device_code) {
    std::string form = "grant_type=" + plat::url_encode("urn:ietf:params:oauth:grant-type:device_code") +
                       "&client_id=" + plat::url_encode(client_id) +
                       "&device_code=" + plat::url_encode(device_code);
    auto r = plat::http_request("POST", "https://login.microsoftonline.com/consumers/oauth2/v2.0/token",
                                form, {{"Content-Type", "application/x-www-form-urlencoded"}});
    if (!r.error.empty()) throw std::runtime_error(r.error);
    json body = json::parse(r.body);
    if (body.contains("error") && body["error"].is_string()) {
        std::string err = body["error"].get<std::string>();
        if (err == "authorization_pending" || err == "slow_down") return std::nullopt;
        throw std::runtime_error(body.value("error_description", err));
    }

    std::string ms_access = body["access_token"].get<std::string>();
    std::optional<std::string> ms_refresh = body.contains("refresh_token") ? std::optional<std::string>(body["refresh_token"].get<std::string>()) : std::nullopt;

    // 1. Xbox Live
    json xbl_req = {
        {"Properties", {{"AuthMethod", "RPS"}, {"SiteName", "user.auth.xboxlive.com"}, {"RpsTicket", "d=" + ms_access}}},
        {"RelyingParty", "http://auth.xboxlive.com"},
        {"TokenType", "JWT"}
    };
    auto r1 = plat::http_request("POST", "https://user.auth.xboxlive.com/user/authenticate",
                                 xbl_req.dump(), {{"Content-Type", "application/json"}});
    json xbl = json::parse(r1.body);
    std::string xbl_token = xbl["Token"].get<std::string>();
    std::string uhs = xbl["DisplayClaims"]["xui"][0]["uhs"].get<std::string>();

    // 2. XSTS
    json xsts_req = {
        {"Properties", {{"SandboxId", "RETAIL"}, {"UserTokens", json::array({xbl_token})}}},
        {"RelyingParty", "rp://api.minecraftservices.com/"},
        {"TokenType", "JWT"}
    };
    auto r2 = plat::http_request("POST", "https://xsts.auth.xboxlive.com/xsts/authorize",
                                 xsts_req.dump(), {{"Content-Type", "application/json"}});
    json xsts = json::parse(r2.body);
    if (!xsts.contains("Token")) throw std::runtime_error("XSTS rejected login (check Xbox account)");
    std::string xsts_token = xsts["Token"].get<std::string>();

    // 3. Minecraft Services
    json mc_req = {{"identityToken", "XBL3.0 x=" + uhs + ";" + xsts_token}};
    auto r3 = plat::http_request("POST", "https://api.minecraftservices.com/authentication/login_with_xbox",
                                 mc_req.dump(), {{"Content-Type", "application/json"}});
    json mc_auth = json::parse(r3.body);
    std::string mc_token = mc_auth["access_token"].get<std::string>();

    // 4. Profile
    auto r4 = plat::http_request("GET", "https://api.minecraftservices.com/minecraft/profile",
                                 "", {{"Authorization", "Bearer " + mc_token}});
    json prof = json::parse(r4.body);
    if (!prof.contains("id") || !prof.contains("name")) {
        throw std::runtime_error("This Microsoft account does not own Minecraft Java Edition");
    }

    Account acc;
    acc.id = plat::uuid_v4();
    acc.kind = "microsoft";
    acc.username = prof["name"].get<std::string>();
    acc.uuid = format_dashed_uuid(prof["id"].get<std::string>());
    acc.access_token = mc_token;
    acc.refresh_token = ms_refresh;
    acc.expires_at = std::chrono::duration_cast<std::chrono::seconds>(
                         std::chrono::system_clock::now().time_since_epoch()).count() + 86000;
    return acc;
}

fs::path ensure_authlib_injector(const LauncherPaths& paths) {
    fs::path jar = paths.authlib_dir / "authlib-injector.jar";
    if (fs::exists(jar)) return jar;
    auto r = plat::http_request("GET", "https://authlib-injector.yushi.moe/artifact/latest.json");
    if (!r.error.empty() || r.status < 200 || r.status >= 300) {
        throw std::runtime_error("Failed fetching authlib-injector metadata");
    }
    json meta = json::parse(r.body);
    std::string url = meta["download_url"].get<std::string>();
    std::string err;
    if (!plat::http_download_file(url, jar, err)) {
        throw std::runtime_error("Failed downloading authlib-injector: " + err);
    }
    return jar;
}

} // namespace tarn::accounts
