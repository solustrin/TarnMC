#include "skins.hpp"
#include "platform.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#else
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>
#endif
#endif

namespace tarn::skins {

namespace {

#ifdef _WIN32
using sock_t = SOCKET;
constexpr sock_t kInvalidSock = INVALID_SOCKET;
inline void close_sock(sock_t s) { if (s != INVALID_SOCKET) closesocket(s); }
#else
using sock_t = int;
constexpr sock_t kInvalidSock = -1;
inline void close_sock(sock_t s) { if (s >= 0) ::close(s); }
#endif

std::string to_lower_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

std::string strip_dashes_lower(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c != '-') out.push_back((char)std::tolower(c));
    }
    return out;
}

std::string normalize_model(const std::string& m) {
    std::string l = to_lower_copy(m);
    return (l == "slim" || l == "alex") ? "slim" : "classic";
}

void write_bytes_file(const fs::path& p, const std::vector<uint8_t>& bytes) {
    std::error_code ec;
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    if (!ofs) throw std::runtime_error("Failed writing skin file: " + p.string());
    ofs.write(reinterpret_cast<const char*>(bytes.data()), (std::streamsize)bytes.size());
    if (!ofs) throw std::runtime_error("Failed saving skin bytes to disk");
}

std::vector<uint8_t> read_bytes_file(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs) return {};
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
}

std::string wrap_pem(const std::string& label, const std::vector<uint8_t>& der) {
    std::string b64 = plat::base64_encode(der.data(), der.size());
    std::string pem = "-----BEGIN " + label + "-----\n";
    for (size_t i = 0; i < b64.size(); i += 64) {
        pem += b64.substr(i, 64) + "\n";
    }
    pem += "-----END " + label + "-----\n";
    return pem;
}

#if defined(_WIN32) || defined(__APPLE__)
void append_der_len(std::vector<uint8_t>& out, size_t len) {
    if (len < 128) {
        out.push_back((uint8_t)len);
    } else if (len < 256) {
        out.push_back(0x81);
        out.push_back((uint8_t)len);
    } else if (len < 65536) {
        out.push_back(0x82);
        out.push_back((uint8_t)((len >> 8) & 0xFF));
        out.push_back((uint8_t)(len & 0xFF));
    } else {
        out.push_back(0x83);
        out.push_back((uint8_t)((len >> 16) & 0xFF));
        out.push_back((uint8_t)((len >> 8) & 0xFF));
        out.push_back((uint8_t)(len & 0xFF));
    }
}

std::vector<uint8_t> der_wrap(uint8_t tag, const std::vector<uint8_t>& body) {
    std::vector<uint8_t> out;
    out.reserve(body.size() + 5);
    out.push_back(tag);
    append_der_len(out, body.size());
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

std::vector<uint8_t> wrap_rsa_pkcs1_in_spki(const std::vector<uint8_t>& pkcs1_pub) {
    // AlgorithmIdentifier for rsaEncryption (1.2.840.113549.1.1.1, NULL)
    static const uint8_t kAlgId[] = {
        0x30, 0x0D, 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86,
        0xF7, 0x0D, 0x01, 0x01, 0x01, 0x05, 0x00
    };
    std::vector<uint8_t> bit_str;
    bit_str.reserve(pkcs1_pub.size() + 1);
    bit_str.push_back(0x00); // 0 unused bits
    bit_str.insert(bit_str.end(), pkcs1_pub.begin(), pkcs1_pub.end());
    auto bit_der = der_wrap(0x03, bit_str);

    std::vector<uint8_t> seq;
    seq.insert(seq.end(), kAlgId, kAlgId + sizeof(kAlgId));
    seq.insert(seq.end(), bit_der.begin(), bit_der.end());
    return der_wrap(0x30, seq);
}
#endif

#ifdef _WIN32
std::vector<uint8_t> der_integer(const uint8_t* data, size_t len) {
    size_t i = 0;
    while (i + 1 < len && data[i] == 0x00) ++i;
    std::vector<uint8_t> val;
    if (data[i] & 0x80) val.push_back(0x00);
    val.insert(val.end(), data + i, data + len);
    return der_wrap(0x02, val);
}
#endif

std::string build_multipart_skin(
    const std::string& boundary,
    const std::string& field_name,
    const std::string& field_value,
    const std::vector<uint8_t>& png_bytes
) {
    std::string body;
    body.reserve(png_bytes.size() + 512);
    body += "--" + boundary + "\r\n";
    body += "Content-Disposition: form-data; name=\"" + field_name + "\"\r\n\r\n";
    body += field_value + "\r\n";
    body += "--" + boundary + "\r\n";
    body += "Content-Disposition: form-data; name=\"file\"; filename=\"skin.png\"\r\n";
    body += "Content-Type: image/png\r\n\r\n";
    body.append(reinterpret_cast<const char*>(png_bytes.data()), png_bytes.size());
    body += "\r\n--" + boundary + "--\r\n";
    return body;
}

bool refresh_msa_token(Account& account, const std::optional<std::string>& msa_client_id) {
    if (account.kind != "microsoft" || !account.refresh_token || account.refresh_token->empty()) return false;
    if (!msa_client_id || msa_client_id->empty()) return false;

    std::string form =
        "grant_type=refresh_token&client_id=" + plat::url_encode(*msa_client_id) +
        "&refresh_token=" + plat::url_encode(*account.refresh_token) +
        "&scope=" + plat::url_encode("XboxLive.signin offline_access");
    auto r = plat::http_request("POST", "https://login.microsoftonline.com/consumers/oauth2/v2.0/token",
                                form, {{"Content-Type", "application/x-www-form-urlencoded"}});
    if (!r.error.empty() || r.status < 200 || r.status >= 300) return false;
    json body = json::parse(r.body, nullptr, false);
    if (body.is_discarded() || !body.contains("access_token")) return false;
    std::string ms_access = body["access_token"].get<std::string>();
    if (body.contains("refresh_token") && body["refresh_token"].is_string()) {
        account.refresh_token = body["refresh_token"].get<std::string>();
    }

    json xbl_req = {
        {"Properties", {{"AuthMethod", "RPS"}, {"SiteName", "user.auth.xboxlive.com"}, {"RpsTicket", "d=" + ms_access}}},
        {"RelyingParty", "http://auth.xboxlive.com"},
        {"TokenType", "JWT"}
    };
    auto r1 = plat::http_request("POST", "https://user.auth.xboxlive.com/user/authenticate",
                                 xbl_req.dump(), {{"Content-Type", "application/json"}});
    json xbl = json::parse(r1.body, nullptr, false);
    if (xbl.is_discarded() || !xbl.contains("Token")) return false;
    std::string xbl_token = xbl["Token"].get<std::string>();
    std::string uhs = xbl["DisplayClaims"]["xui"][0]["uhs"].get<std::string>();

    json xsts_req = {
        {"Properties", {{"SandboxId", "RETAIL"}, {"UserTokens", json::array({xbl_token})}}},
        {"RelyingParty", "rp://api.minecraftservices.com/"},
        {"TokenType", "JWT"}
    };
    auto r2 = plat::http_request("POST", "https://xsts.auth.xboxlive.com/xsts/authorize",
                                 xsts_req.dump(), {{"Content-Type", "application/json"}});
    json xsts = json::parse(r2.body, nullptr, false);
    if (xsts.is_discarded() || !xsts.contains("Token")) return false;
    std::string xsts_token = xsts["Token"].get<std::string>();

    json mc_req = {{"identityToken", "XBL3.0 x=" + uhs + ";" + xsts_token}};
    auto r3 = plat::http_request("POST", "https://api.minecraftservices.com/authentication/login_with_xbox",
                                 mc_req.dump(), {{"Content-Type", "application/json"}});
    json mc_auth = json::parse(r3.body, nullptr, false);
    if (mc_auth.is_discarded() || !mc_auth.contains("access_token")) return false;

    account.access_token = mc_auth["access_token"].get<std::string>();
    account.expires_at = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::system_clock::now().time_since_epoch()).count() + 86000;
    return true;
}

bool parse_yggdrasil_profile_skin(const json& prof, std::string& url_out, std::string& model_out) {
    if (!prof.contains("properties") || !prof["properties"].is_array()) return false;
    for (const auto& prop : prof["properties"]) {
        if (prop.value("name", "") == "textures" && prop.contains("value") && prop["value"].is_string()) {
            std::string decoded = plat::base64_decode(prop["value"].get<std::string>());
            json tex = json::parse(decoded, nullptr, false);
            if (!tex.is_discarded() && tex.contains("textures") && tex["textures"].contains("SKIN")) {
                const auto& skin = tex["textures"]["SKIN"];
                url_out = skin.value("url", "");
                model_out = "classic";
                if (skin.contains("metadata") && skin["metadata"].is_object()) {
                    model_out = normalize_model(skin["metadata"].value("model", "classic"));
                }
                return !url_out.empty();
            }
        }
    }
    return false;
}

std::vector<uint8_t> download_url_bytes(const std::string& url) {
    auto r = plat::http_request("GET", url);
    if (!r.error.empty() || r.status < 200 || r.status >= 300) {
        throw std::runtime_error("Failed downloading skin texture (" +
                                 (r.error.empty() ? ("HTTP " + std::to_string(r.status)) : r.error) + ")");
    }
    return std::vector<uint8_t>(r.body.begin(), r.body.end());
}

void send_http_response(sock_t sock, int status, const char* status_text,
                        const std::string& content_type, const void* data, size_t len,
                        const std::string& extra_headers = "") {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status << " " << status_text << "\r\n";
    if (!content_type.empty()) oss << "Content-Type: " << content_type << "\r\n";
    oss << "Content-Length: " << len << "\r\n";
    if (!extra_headers.empty()) oss << extra_headers;
    oss << "Connection: close\r\n\r\n";
    std::string hdr = oss.str();

    auto send_all = [&](const char* ptr, size_t n) {
        size_t sent = 0;
        while (sent < n) {
            int rc = send(sock, ptr + sent, (int)(n - sent), 0);
            if (rc <= 0) break;
            sent += (size_t)rc;
        }
    };
    send_all(hdr.data(), hdr.size());
    if (data && len > 0) send_all(reinterpret_cast<const char*>(data), len);
}

} // namespace

// ---------- PNG Validation & Mojang Lookup ----------

PngInfo validate_skin_png(const std::vector<uint8_t>& bytes, bool strict_mojang_dims) {
    static const uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (bytes.size() < 33 || std::memcmp(bytes.data(), kPngSig, 8) != 0 ||
        std::memcmp(bytes.data() + 12, "IHDR", 4) != 0) {
        throw std::runtime_error("Selected file is not a valid PNG image.");
    }
    auto rd32 = [&](size_t off) -> uint32_t {
        return ((uint32_t)bytes[off] << 24) | ((uint32_t)bytes[off + 1] << 16) |
               ((uint32_t)bytes[off + 2] << 8) | (uint32_t)bytes[off + 3];
    };
    uint32_t w = rd32(16);
    uint32_t h = rd32(20);
    if (strict_mojang_dims) {
        if (!(w == 64 && (h == 64 || h == 32))) {
            throw std::runtime_error("Microsoft skins must be 64x64 or 64x32 PNG (got " +
                                     std::to_string(w) + "x" + std::to_string(h) + ").");
        }
    } else {
        bool valid_ratio = (w == h || w == h * 2);
        if (!valid_ratio || w < 64 || w > 1024 || (w % 64) != 0) {
            throw std::runtime_error("Skin PNG must be 64x64, 64x32, or an HD multiple (got " +
                                     std::to_string(w) + "x" + std::to_string(h) + ").");
        }
    }
    return PngInfo{w, h};
}

FetchedSkin fetch_skin_by_username(const std::string& raw_username) {
    std::string username = raw_username;
    while (!username.empty() && std::isspace((unsigned char)username.front())) username.erase(username.begin());
    while (!username.empty() && std::isspace((unsigned char)username.back())) username.pop_back();
    if (username.empty() || username.size() > 32) {
        throw std::runtime_error("Enter a valid Minecraft username.");
    }

    auto r1 = plat::http_request("GET", "https://api.mojang.com/users/profiles/minecraft/" + plat::url_encode(username));
    if (!r1.error.empty()) throw std::runtime_error("Mojang lookup failed: " + r1.error);
    if (r1.status == 204 || r1.status == 404) {
        throw std::runtime_error("Minecraft player \"" + username + "\" not found.");
    }
    if (r1.status < 200 || r1.status >= 300) {
        throw std::runtime_error("Mojang API returned HTTP " + std::to_string(r1.status));
    }
    json user = json::parse(r1.body);
    std::string uuid = user.value("id", "");
    std::string canonical = user.value("name", username);
    if (uuid.empty()) throw std::runtime_error("Mojang returned an invalid player profile.");

    auto r2 = plat::http_request("GET", "https://sessionserver.mojang.com/session/minecraft/profile/" + uuid);
    if (!r2.error.empty() || r2.status < 200 || r2.status >= 300) {
        throw std::runtime_error("Failed fetching player skin profile from Mojang.");
    }
    json prof = json::parse(r2.body);
    std::string url, model;
    if (!parse_yggdrasil_profile_skin(prof, url, model)) {
        throw std::runtime_error("Player \"" + canonical + "\" does not have a custom skin.");
    }

    auto png = download_url_bytes(url);
    validate_skin_png(png, false);
    return FetchedSkin{canonical, model, url, std::move(png)};
}

// ---------- Account Skin Management ----------

std::string refresh_account_skin(
    const LauncherPaths& paths,
    Account& account,
    const std::optional<std::string>& msa_client_id
) {
    if (account.kind == "offline") {
        if (account.skin_file && fs::exists(paths.skins_dir / *account.skin_file)) {
            return paths.skin_data_uri(*account.skin_file);
        }
        account.skin_file = std::nullopt;
        return "";
    }

    std::string skin_url;
    std::string model = "classic";

    if (account.kind == "microsoft") {
        if (!account.access_token || account.access_token->empty()) {
            throw std::runtime_error("Microsoft account token is missing. Please sign in again.");
        }
        auto fetch_prof = [&]() {
            return plat::http_request("GET", "https://api.minecraftservices.com/minecraft/profile", "",
                                      {{"Authorization", "Bearer " + *account.access_token}});
        };
        auto r = fetch_prof();
        if (r.status == 401 && refresh_msa_token(account, msa_client_id)) {
            r = fetch_prof();
        }
        if (!r.error.empty()) throw std::runtime_error("Failed fetching Microsoft profile: " + r.error);
        if (r.status == 401) throw std::runtime_error("Microsoft session expired. Re-add your Microsoft account to refresh.");
        if (r.status < 200 || r.status >= 300) {
            throw std::runtime_error("Minecraft Services returned HTTP " + std::to_string(r.status));
        }
        json prof = json::parse(r.body);
        if (prof.contains("skins") && prof["skins"].is_array()) {
            for (const auto& sk : prof["skins"]) {
                if (sk.value("state", "") == "ACTIVE" || skin_url.empty()) {
                    skin_url = sk.value("url", "");
                    model = normalize_model(sk.value("variant", "CLASSIC"));
                    if (sk.value("state", "") == "ACTIVE") break;
                }
            }
        }
    } else if (account.kind == "authlib" || account.kind == "elyby") {
        std::string base = (account.kind == "elyby")
            ? "https://authserver.ely.by/api/authlib-injector"
            : account.auth_server_url.value_or("");
        while (!base.empty() && base.back() == '/') base.pop_back();
        if (base.empty()) throw std::runtime_error("Missing auth server URL for account.");

        std::string uid = strip_dashes_lower(account.uuid);
        auto r = plat::http_request("GET", base + "/sessionserver/session/minecraft/profile/" + uid);
        if (r.error.empty() && r.status >= 200 && r.status < 300 && !r.body.empty()) {
            json prof = json::parse(r.body, nullptr, false);
            if (!prof.is_discarded()) {
                parse_yggdrasil_profile_skin(prof, skin_url, model);
            }
        }
        if (skin_url.empty() && account.kind == "elyby") {
            // Fallback to Ely.by textures endpoint by username
            auto re = plat::http_request("GET", "https://skinsystem.ely.by/textures/" + plat::url_encode(account.username));
            if (re.error.empty() && re.status >= 200 && re.status < 300 && !re.body.empty()) {
                json ej = json::parse(re.body, nullptr, false);
                if (!ej.is_discarded() && ej.contains("SKIN") && ej["SKIN"].is_object()) {
                    skin_url = ej["SKIN"].value("url", "");
                    if (ej["SKIN"].contains("metadata") && ej["SKIN"]["metadata"].is_object()) {
                        model = normalize_model(ej["SKIN"]["metadata"].value("model", "classic"));
                    }
                }
            }
        }
    }

    if (skin_url.empty()) {
        if (account.skin_file) {
            std::error_code ec;
            fs::remove(paths.skins_dir / *account.skin_file, ec);
        }
        account.skin_file = std::nullopt;
        account.skin_url = std::nullopt;
        account.skin_model = "classic";
        return "";
    }

    auto png = download_url_bytes(skin_url);
    validate_skin_png(png, false);
    std::string fn = account.id + ".png";
    write_bytes_file(paths.skins_dir / fn, png);
    account.skin_file = fn;
    account.skin_model = model;
    account.skin_url = skin_url;
    return paths.skin_data_uri(fn);
}

std::string apply_account_skin(
    const LauncherPaths& paths,
    Account& account,
    const std::vector<uint8_t>& png_bytes,
    const std::string& raw_model,
    const std::optional<std::string>& msa_client_id
) {
    std::string model = normalize_model(raw_model);

    if (account.kind == "elyby") {
        throw std::runtime_error("Ely.by skins are managed on ely.by/skins. Open Ely.by Skins, change your skin there, then click Refresh.");
    }

    if (account.kind == "offline") {
        validate_skin_png(png_bytes, false);
        std::string fn = account.id + ".png";
        write_bytes_file(paths.skins_dir / fn, png_bytes);
        account.skin_file = fn;
        account.skin_model = model;
        account.skin_url = std::nullopt;
        return paths.skin_data_uri(fn);
    }

    if (account.kind == "microsoft") {
        validate_skin_png(png_bytes, true);
        if (!account.access_token || account.access_token->empty()) {
            throw std::runtime_error("Microsoft account token is missing. Please sign in again.");
        }
        std::string boundary = "----TarnSkinBoundary" + strip_dashes_lower(plat::uuid_v4()).substr(0, 12);
        std::string body = build_multipart_skin(boundary, "variant", model, png_bytes);
        auto do_upload = [&]() {
            return plat::http_request(
                "POST",
                "https://api.minecraftservices.com/minecraft/profile/skins",
                body,
                {
                    {"Authorization", "Bearer " + *account.access_token},
                    {"Content-Type", "multipart/form-data; boundary=" + boundary}
                }
            );
        };
        auto r = do_upload();
        if (r.status == 401 && refresh_msa_token(account, msa_client_id)) {
            r = do_upload();
        }
        if (!r.error.empty()) throw std::runtime_error("Failed uploading skin to Microsoft: " + r.error);
        if (r.status == 401) throw std::runtime_error("Microsoft session expired. Re-add your Microsoft account to upload skins.");
        if (r.status < 200 || r.status >= 300) {
            std::string detail;
            json ej = json::parse(r.body, nullptr, false);
            if (!ej.is_discarded()) detail = ej.value("errorMessage", ej.value("error", ""));
            throw std::runtime_error("Microsoft rejected skin upload (HTTP " + std::to_string(r.status) +
                                     (detail.empty() ? ")" : (": " + detail + ")")));
        }

        std::string fn = account.id + ".png";
        write_bytes_file(paths.skins_dir / fn, png_bytes);
        account.skin_file = fn;
        account.skin_model = model;
        json resp = json::parse(r.body, nullptr, false);
        if (!resp.is_discarded() && resp.contains("skins") && resp["skins"].is_array()) {
            for (const auto& sk : resp["skins"]) {
                if (sk.value("state", "") == "ACTIVE" && sk.contains("url")) {
                    account.skin_url = sk["url"].get<std::string>();
                    break;
                }
            }
        }
        return paths.skin_data_uri(fn);
    }

    if (account.kind == "authlib") {
        validate_skin_png(png_bytes, false);
        if (!account.access_token || account.access_token->empty()) {
            throw std::runtime_error("Authlib account token is missing. Please sign in again.");
        }
        std::string base = account.auth_server_url.value_or("");
        while (!base.empty() && base.back() == '/') base.pop_back();
        if (base.empty()) throw std::runtime_error("Missing Authlib server URL.");

        std::string uid = strip_dashes_lower(account.uuid);
        std::string boundary = "----TarnSkinBoundary" + strip_dashes_lower(plat::uuid_v4()).substr(0, 12);
        // Yggdrasil spec: model is "" for classic/default or "slim" for Alex
        std::string ygg_model = (model == "slim") ? "slim" : "";
        std::string body = build_multipart_skin(boundary, "model", ygg_model, png_bytes);
        auto r = plat::http_request(
            "PUT",
            base + "/api/user/profile/" + uid + "/skin",
            body,
            {
                {"Authorization", "Bearer " + *account.access_token},
                {"Content-Type", "multipart/form-data; boundary=" + boundary}
            }
        );
        if (!r.error.empty()) throw std::runtime_error("Failed uploading skin to Authlib server: " + r.error);
        if (r.status < 200 || r.status >= 300) {
            std::string detail;
            json ej = json::parse(r.body, nullptr, false);
            if (!ej.is_discarded()) detail = ej.value("errorMessage", "");
            throw std::runtime_error("Authlib server rejected skin upload (HTTP " + std::to_string(r.status) +
                                     (detail.empty() ? ")" : (": " + detail + ")")));
        }

        std::string fn = account.id + ".png";
        write_bytes_file(paths.skins_dir / fn, png_bytes);
        account.skin_file = fn;
        account.skin_model = model;
        return paths.skin_data_uri(fn);
    }

    throw std::runtime_error("Unsupported account type: " + account.kind);
}

void reset_account_skin(
    const LauncherPaths& paths,
    Account& account,
    const std::optional<std::string>& msa_client_id
) {
    if (account.kind == "microsoft") {
        if (!account.access_token || account.access_token->empty()) {
            throw std::runtime_error("Microsoft account token is missing.");
        }
        auto do_del = [&]() {
            return plat::http_request("DELETE", "https://api.minecraftservices.com/minecraft/profile/skins/active",
                                      "", {{"Authorization", "Bearer " + *account.access_token}});
        };
        auto r = do_del();
        if (r.status == 401 && refresh_msa_token(account, msa_client_id)) {
            r = do_del();
        }
        if (!r.error.empty()) throw std::runtime_error("Failed resetting Microsoft skin: " + r.error);
        if (r.status < 200 || r.status >= 300) {
            throw std::runtime_error("Microsoft skin reset failed (HTTP " + std::to_string(r.status) + ")");
        }
    } else if (account.kind == "authlib") {
        std::string base = account.auth_server_url.value_or("");
        while (!base.empty() && base.back() == '/') base.pop_back();
        if (!base.empty() && account.access_token && !account.access_token->empty()) {
            std::string uid = strip_dashes_lower(account.uuid);
            auto r = plat::http_request("DELETE", base + "/api/user/profile/" + uid + "/skin",
                                        "", {{"Authorization", "Bearer " + *account.access_token}});
            if (!r.error.empty() || (r.status != 204 && (r.status < 200 || r.status >= 300))) {
                throw std::runtime_error("Authlib skin reset failed (HTTP " + std::to_string(r.status) + ")");
            }
        }
    } else if (account.kind == "elyby") {
        throw std::runtime_error("Manage or reset your Ely.by skin on ely.by/skins, then click Refresh.");
    }

    if (account.skin_file) {
        std::error_code ec;
        fs::remove(paths.skins_dir / *account.skin_file, ec);
    }
    account.skin_file = std::nullopt;
    account.skin_url = std::nullopt;
    account.skin_model = "classic";
}

// ---------- LocalSkinServer Crypto (RSA-2048 + SHA1withRSA) ----------

struct LocalSkinServer::CryptoImpl {
#ifdef _WIN32
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_KEY_HANDLE hKey = nullptr;

    CryptoImpl() {
        if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_RSA_ALGORITHM, nullptr, 0) != 0) return;
        if (BCryptGenerateKeyPair(hAlg, &hKey, 2048, 0) != 0) return;
        if (BCryptFinalizeKeyPair(hKey, 0) != 0) {
            BCryptDestroyKey(hKey);
            hKey = nullptr;
        }
    }
    ~CryptoImpl() {
        if (hKey) BCryptDestroyKey(hKey);
        if (hAlg) BCryptCloseAlgorithmProvider(hAlg, 0);
    }

    std::string export_public_pem() const {
        if (!hKey) return "";
        DWORD cb = 0;
        if (BCryptExportKey(hKey, nullptr, BCRYPT_RSAPUBLIC_BLOB, nullptr, 0, &cb, 0) != 0 || cb < sizeof(BCRYPT_RSAKEY_BLOB)) {
            return "";
        }
        std::vector<uint8_t> blob(cb);
        if (BCryptExportKey(hKey, nullptr, BCRYPT_RSAPUBLIC_BLOB, blob.data(), cb, &cb, 0) != 0) {
            return "";
        }
        const auto* hdr = reinterpret_cast<const BCRYPT_RSAKEY_BLOB*>(blob.data());
        const uint8_t* exp_ptr = blob.data() + sizeof(BCRYPT_RSAKEY_BLOB);
        const uint8_t* mod_ptr = exp_ptr + hdr->cbPublicExp;
        auto mod_der = der_integer(mod_ptr, hdr->cbModulus);
        auto exp_der = der_integer(exp_ptr, hdr->cbPublicExp);
        std::vector<uint8_t> pkcs1_body;
        pkcs1_body.insert(pkcs1_body.end(), mod_der.begin(), mod_der.end());
        pkcs1_body.insert(pkcs1_body.end(), exp_der.begin(), exp_der.end());
        auto pkcs1 = der_wrap(0x30, pkcs1_body);
        auto spki = wrap_rsa_pkcs1_in_spki(pkcs1);
        return wrap_pem("PUBLIC KEY", spki);
    }

    std::string sign_sha1_b64(const std::string& message) const {
        if (!hKey) return "";
        auto hash = plat::sha1_bytes(reinterpret_cast<const uint8_t*>(message.data()), message.size());
        if (hash.empty()) return "";
        BCRYPT_PKCS1_PADDING_INFO pad{};
        pad.pszAlgId = BCRYPT_SHA1_ALGORITHM;
        DWORD sig_len = 0;
        if (BCryptSignHash(hKey, &pad, hash.data(), (ULONG)hash.size(), nullptr, 0, &sig_len, BCRYPT_PAD_PKCS1) != 0 || sig_len == 0) {
            return "";
        }
        std::vector<uint8_t> sig(sig_len);
        if (BCryptSignHash(hKey, &pad, hash.data(), (ULONG)hash.size(), sig.data(), sig_len, &sig_len, BCRYPT_PAD_PKCS1) != 0) {
            return "";
        }
        return plat::base64_encode(sig.data(), sig_len);
    }
#elif defined(__APPLE__)
    SecKeyRef priv_key = nullptr;
    SecKeyRef pub_key = nullptr;

    CryptoImpl() {
        const void* keys[] = {kSecAttrKeyType, kSecAttrKeySizeInBits};
        int bits = 2048;
        CFNumberRef cfBits = CFNumberCreate(nullptr, kCFNumberIntType, &bits);
        const void* vals[] = {kSecAttrKeyTypeRSA, cfBits};
        CFDictionaryRef attrs = CFDictionaryCreate(nullptr, keys, vals, 2,
                                                   &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFErrorRef err = nullptr;
        priv_key = SecKeyCreateRandomKey(attrs, &err);
        if (err) CFRelease(err);
        CFRelease(attrs);
        CFRelease(cfBits);
        if (priv_key) pub_key = SecKeyCopyPublicKey(priv_key);
    }
    ~CryptoImpl() {
        if (pub_key) CFRelease(pub_key);
        if (priv_key) CFRelease(priv_key);
    }

    std::string export_public_pem() const {
        if (!pub_key) return "";
        CFErrorRef err = nullptr;
        CFDataRef data = SecKeyCopyExternalRepresentation(pub_key, &err);
        if (err) CFRelease(err);
        if (!data) return "";
        const uint8_t* ptr = CFDataGetBytePtr(data);
        size_t len = (size_t)CFDataGetLength(data);
        std::vector<uint8_t> pkcs1(ptr, ptr + len);
        CFRelease(data);
        auto spki = wrap_rsa_pkcs1_in_spki(pkcs1);
        return wrap_pem("PUBLIC KEY", spki);
    }

    std::string sign_sha1_b64(const std::string& message) const {
        if (!priv_key) return "";
        CFDataRef msg = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(message.data()), (CFIndex)message.size());
        CFErrorRef err = nullptr;
        CFDataRef sig = SecKeyCreateSignature(priv_key, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA1, msg, &err);
        CFRelease(msg);
        if (err) CFRelease(err);
        if (!sig) return "";
        std::string b64 = plat::base64_encode(CFDataGetBytePtr(sig), (size_t)CFDataGetLength(sig));
        CFRelease(sig);
        return b64;
    }
#else
    EVP_PKEY* pkey = nullptr;

    CryptoImpl() {
        EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr);
        if (ctx) {
            if (EVP_PKEY_keygen_init(ctx) > 0 && EVP_PKEY_CTX_set_rsa_keygen_bits(ctx, 2048) > 0) {
                EVP_PKEY_keygen(ctx, &pkey);
            }
            EVP_PKEY_CTX_free(ctx);
        }
    }
    ~CryptoImpl() {
        if (pkey) EVP_PKEY_free(pkey);
    }

    std::string export_public_pem() const {
        if (!pkey) return "";
        int len = i2d_PUBKEY(pkey, nullptr);
        if (len <= 0) return "";
        std::vector<uint8_t> spki((size_t)len);
        unsigned char* p = spki.data();
        i2d_PUBKEY(pkey, &p);
        return wrap_pem("PUBLIC KEY", spki);
    }

    std::string sign_sha1_b64(const std::string& message) const {
        if (!pkey) return "";
        EVP_MD_CTX* mctx = EVP_MD_CTX_new();
        if (!mctx) return "";
        std::string b64;
        if (EVP_DigestSignInit(mctx, nullptr, EVP_sha1(), nullptr, pkey) == 1) {
            size_t sig_len = 0;
            if (EVP_DigestSign(mctx, nullptr, &sig_len,
                               reinterpret_cast<const unsigned char*>(message.data()), message.size()) == 1) {
                std::vector<uint8_t> sig(sig_len);
                if (EVP_DigestSign(mctx, sig.data(), &sig_len,
                                   reinterpret_cast<const unsigned char*>(message.data()), message.size()) == 1) {
                    b64 = plat::base64_encode(sig.data(), sig_len);
                }
            }
        }
        EVP_MD_CTX_free(mctx);
        return b64;
    }
#endif
};

// ---------- LocalSkinServer HTTP Implementation ----------

LocalSkinServer::LocalSkinServer() = default;
LocalSkinServer::~LocalSkinServer() { stop(); }

std::string LocalSkinServer::ensure_started() {
    if (running_.load() && port_ != 0) {
        return "http://127.0.0.1:" + std::to_string(port_);
    }
    std::lock_guard<std::mutex> lk(mu_);
    if (running_.load() && port_ != 0) {
        return "http://127.0.0.1:" + std::to_string(port_);
    }

    if (!crypto_) {
        crypto_ = std::make_unique<CryptoImpl>();
        public_key_pem_ = crypto_->export_public_pem();
    }

    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == kInvalidSock) {
        throw std::runtime_error("Failed creating local skin server socket.");
    }
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0; // ephemeral free port
    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(s, 16) != 0) {
        close_sock(s);
        throw std::runtime_error("Failed binding local skin server on 127.0.0.1.");
    }

    sockaddr_in bound{};
#ifdef _WIN32
    int blen = sizeof(bound);
#else
    socklen_t blen = sizeof(bound);
#endif
    if (getsockname(s, reinterpret_cast<sockaddr*>(&bound), &blen) != 0) {
        close_sock(s);
        throw std::runtime_error("Failed reading local skin server port.");
    }

    listen_sock_ = (intptr_t)s;
    port_ = ntohs(bound.sin_port);
    running_.store(true);
    worker_ = std::thread(&LocalSkinServer::server_loop, this);
    return "http://127.0.0.1:" + std::to_string(port_);
}

void LocalSkinServer::stop() {
    if (!running_.exchange(false)) return;
    sock_t s = (sock_t)listen_sock_;
    listen_sock_ = (intptr_t)kInvalidSock;
    if (s != kInvalidSock) close_sock(s);
    if (worker_.joinable()) worker_.join();
}

void LocalSkinServer::sync_accounts(const LauncherPaths& paths, const std::vector<Account>& accounts) {
    std::map<std::string, ProfileEntry> next_uuid;
    std::map<std::string, ProfileEntry> next_name;
    std::map<std::string, std::vector<uint8_t>> next_tex;

    for (const auto& acc : accounts) {
        if (acc.kind != "offline" || !acc.skin_file || acc.skin_file->empty()) continue;
        fs::path fp = paths.skins_dir / *acc.skin_file;
        auto bytes = read_bytes_file(fp);
        if (bytes.empty()) continue;

        std::string hash = plat::sha1_hex(bytes.data(), bytes.size());
        std::string uid = strip_dashes_lower(acc.uuid);
        ProfileEntry entry{uid, acc.username, normalize_model(acc.skin_model), hash};
        next_uuid[uid] = entry;
        next_name[to_lower_copy(acc.username)] = entry;
        next_tex[hash] = std::move(bytes);
    }

    std::lock_guard<std::mutex> lk(mu_);
    by_uuid_ = std::move(next_uuid);
    by_name_lower_ = std::move(next_name);
    textures_by_hash_ = std::move(next_tex);
}

std::string LocalSkinServer::build_metadata_json() const {
    json meta = {
        {"meta", {
            {"serverName", "Tarn Local Skin"},
            {"implementationName", "tarn-local-skin"},
            {"implementationVersion", "1.0.0"},
            {"feature.no_mojang_namespace", true}
        }},
        {"skinDomains", json::array({"127.0.0.1", "localhost"})},
        {"signaturePublickey", public_key_pem_}
    };
    return meta.dump();
}

std::string LocalSkinServer::prefetched_metadata_base64() const {
    std::string raw = build_metadata_json();
    return plat::base64_encode(reinterpret_cast<const uint8_t*>(raw.data()), raw.size());
}

std::optional<LocalSkinServer::SignedTexture> LocalSkinServer::signed_texture_for_account(const Account& acc) const {
    std::string uid = strip_dashes_lower(acc.uuid);
    std::optional<ProfileEntry> prof;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = by_uuid_.find(uid);
        if (it != by_uuid_.end()) prof = it->second;
    }
    if (!prof || port_ == 0) return std::nullopt;

    int64_t ts = std::chrono::duration_cast<std::chrono::milliseconds>(
                     std::chrono::system_clock::now().time_since_epoch()).count();
    json skin_obj = {
        {"url", "http://127.0.0.1:" + std::to_string(port_) + "/textures/" + prof->skin_hash + ".png"}
    };
    if (prof->model == "slim") {
        skin_obj["metadata"] = {{"model", "slim"}};
    }
    json tex_payload = {
        {"timestamp", ts},
        {"profileId", prof->uuid_nodash},
        {"profileName", prof->username},
        {"textures", {{"SKIN", skin_obj}}}
    };
    std::string tex_str = tex_payload.dump();
    std::string val_b64 = plat::base64_encode(reinterpret_cast<const uint8_t*>(tex_str.data()), tex_str.size());
    std::string sig_b64 = crypto_ ? crypto_->sign_sha1_b64(val_b64) : "";
    return SignedTexture{std::move(val_b64), std::move(sig_b64)};
}

void LocalSkinServer::server_loop() {
    while (running_.load()) {
        sock_t ls = (sock_t)listen_sock_;
        if (ls == kInvalidSock) break;

        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(ls, &rfds);
        timeval tv{0, 200000};
        int ready = select((int)ls + 1, &rfds, nullptr, nullptr, &tv);
        if (ready <= 0) continue;

        sockaddr_in cli{};
#ifdef _WIN32
        int clen = sizeof(cli);
#else
        socklen_t clen = sizeof(cli);
#endif
        sock_t cs = accept(ls, reinterpret_cast<sockaddr*>(&cli), &clen);
        if (cs == kInvalidSock) continue;

        handle_client((intptr_t)cs);
        close_sock(cs);
    }
}

void LocalSkinServer::handle_client(intptr_t client_sock) {
    sock_t cs = (sock_t)client_sock;
#ifdef _WIN32
    DWORD to = 3000;
    setsockopt(cs, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&to), sizeof(to));
    setsockopt(cs, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&to), sizeof(to));
#else
    timeval to{3, 0};
    setsockopt(cs, SOL_SOCKET, SO_RCVTIMEO, &to, sizeof(to));
    setsockopt(cs, SOL_SOCKET, SO_SNDTIMEO, &to, sizeof(to));
#endif

    std::string req;
    req.reserve(2048);
    char buf[2048];
    size_t header_end = std::string::npos;
    size_t content_len = 0;
    while (req.size() < 65536) {
        int n = recv(cs, buf, sizeof(buf), 0);
        if (n <= 0) break;
        req.append(buf, (size_t)n);
        if (header_end == std::string::npos) {
            header_end = req.find("\r\n\r\n");
            if (header_end != std::string::npos) {
                std::string hdrs = to_lower_copy(req.substr(0, header_end));
                size_t cl = hdrs.find("content-length:");
                if (cl != std::string::npos) {
                    size_t nl = hdrs.find("\r\n", cl);
                    std::string val = hdrs.substr(cl + 15, nl == std::string::npos ? std::string::npos : nl - (cl + 15));
                    try { content_len = (size_t)std::stoul(val); } catch (...) {}
                }
            }
        }
        if (header_end != std::string::npos && req.size() >= header_end + 4 + content_len) break;
    }
    if (header_end == std::string::npos) return;

    std::string first_line = req.substr(0, req.find("\r\n"));
    std::istringstream iss(first_line);
    std::string method, full_target;
    iss >> method >> full_target;
    std::string path = full_target;
    size_t qpos = path.find('?');
    if (qpos != std::string::npos) path = path.substr(0, qpos);
    std::string body = req.substr(header_end + 4);

    // 1. Root API Metadata
    if (method == "GET" && (path == "/" || path.empty())) {
        std::string payload = build_metadata_json();
        send_http_response(cs, 200, "OK", "application/json; charset=utf-8",
                           payload.data(), payload.size(), "X-Authlib-Injector-API-Location: /\r\n");
        return;
    }

    // 2. Texture PNG serving: /textures/<hash>.png
    if (method == "GET" && path.rfind("/textures/", 0) == 0) {
        std::string hash = path.substr(10);
        if (hash.size() > 4 && hash.substr(hash.size() - 4) == ".png") {
            hash = hash.substr(0, hash.size() - 4);
        }
        std::vector<uint8_t> png;
        {
            std::lock_guard<std::mutex> lk(mu_);
            auto it = textures_by_hash_.find(hash);
            if (it != textures_by_hash_.end()) png = it->second;
        }
        if (png.empty()) {
            send_http_response(cs, 404, "Not Found", "text/plain", "Not Found", 9);
            return;
        }
        send_http_response(cs, 200, "OK", "image/png", png.data(), png.size());
        return;
    }

    // 3. Sessionserver Profile: /sessionserver/session/minecraft/profile/<uuid>
    const std::string prof_prefix = "/sessionserver/session/minecraft/profile/";
    if (method == "GET" && path.rfind(prof_prefix, 0) == 0) {
        std::string uid = strip_dashes_lower(path.substr(prof_prefix.size()));
        std::optional<ProfileEntry> prof;
        {
            std::lock_guard<std::mutex> lk(mu_);
            auto it = by_uuid_.find(uid);
            if (it != by_uuid_.end()) prof = it->second;
        }
        if (!prof) {
            send_http_response(cs, 204, "No Content", "", nullptr, 0);
            return;
        }
        int64_t ts = std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::system_clock::now().time_since_epoch()).count();
        json skin_obj = {
            {"url", "http://127.0.0.1:" + std::to_string(port_) + "/textures/" + prof->skin_hash + ".png"}
        };
        if (prof->model == "slim") {
            skin_obj["metadata"] = {{"model", "slim"}};
        }
        json tex_payload = {
            {"timestamp", ts},
            {"profileId", prof->uuid_nodash},
            {"profileName", prof->username},
            {"textures", {{"SKIN", skin_obj}}}
        };
        std::string tex_str = tex_payload.dump();
        std::string val_b64 = plat::base64_encode(reinterpret_cast<const uint8_t*>(tex_str.data()), tex_str.size());
        std::string sig_b64 = crypto_ ? crypto_->sign_sha1_b64(val_b64) : "";

        json prop = {{"name", "textures"}, {"value", val_b64}};
        if (!sig_b64.empty()) prop["signature"] = sig_b64;

        json resp = {
            {"id", prof->uuid_nodash},
            {"name", prof->username},
            {"properties", json::array({prop})}
        };
        std::string out = resp.dump();
        send_http_response(cs, 200, "OK", "application/json; charset=utf-8", out.data(), out.size());
        return;
    }

    // 4. Username -> UUID bulk lookup: POST /api/profiles/minecraft
    if (method == "POST" && (path == "/api/profiles/minecraft" || path == "/minecraftservices/minecraft/profile/lookup/bulk/byname")) {
        json req_names = json::parse(body, nullptr, false);
        json arr = json::array();
        if (req_names.is_array()) {
            std::lock_guard<std::mutex> lk(mu_);
            for (const auto& item : req_names) {
                if (!item.is_string()) continue;
                auto it = by_name_lower_.find(to_lower_copy(item.get<std::string>()));
                if (it != by_name_lower_.end()) {
                    arr.push_back({{"id", it->second.uuid_nodash}, {"name", it->second.username}});
                }
            }
        }
        std::string out = arr.dump();
        send_http_response(cs, 200, "OK", "application/json; charset=utf-8", out.data(), out.size());
        return;
    }

    // 5. Single username lookup: GET /api/users/profiles/minecraft/<name>
    const std::string name_prefix = "/api/users/profiles/minecraft/";
    if (method == "GET" && path.rfind(name_prefix, 0) == 0) {
        std::string name = to_lower_copy(path.substr(name_prefix.size()));
        std::optional<ProfileEntry> prof;
        {
            std::lock_guard<std::mutex> lk(mu_);
            auto it = by_name_lower_.find(name);
            if (it != by_name_lower_.end()) prof = it->second;
        }
        if (!prof) {
            send_http_response(cs, 204, "No Content", "", nullptr, 0);
            return;
        }
        std::string out = json{{"id", prof->uuid_nodash}, {"name", prof->username}}.dump();
        send_http_response(cs, 200, "OK", "application/json; charset=utf-8", out.data(), out.size());
        return;
    }

    // 6. Player attributes (modern MC 1.19+ quiet compatibility)
    if (method == "GET" && path == "/minecraftservices/player/attributes") {
        std::string out = R"({"privileges":{"onlineChat":{"enabled":true},"multiplayerServer":{"enabled":true},"multiplayerRealms":{"enabled":false},"telemetry":{"enabled":false}}})";
        send_http_response(cs, 200, "OK", "application/json; charset=utf-8", out.data(), out.size());
        return;
    }

    send_http_response(cs, 204, "No Content", "", nullptr, 0);
}

} // namespace tarn::skins
