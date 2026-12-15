#include "platform.hpp"
#include "../third_party/miniz.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <random>
#include <sstream>
#include <thread>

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
#include <winhttp.h>
#include <bcrypt.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <gdiplus.h>
#else
#include <arpa/inet.h>
#include <curl/curl.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#include <mach-o/dyld.h>
#else
#include <openssl/md5.h>
#include <openssl/sha.h>
#endif
#endif

namespace tarn::plat {

namespace {

#ifdef _WIN32
std::wstring to_wide(const std::string& s) {
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(sz, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), sz);
    return w;
}

std::string to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(sz, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), sz, nullptr, nullptr);
    return s;
}

std::wstring quote_win_arg(const std::string& arg) {
    std::wstring w = to_wide(arg);
    if (w.empty()) return L"\"\"";
    if (w.find_first_of(L" \t\n\v\"") == std::wstring::npos) return w;
    std::wstring out = L"\"";
    for (auto it = w.begin(); ; ++it) {
        size_t backslashes = 0;
        while (it != w.end() && *it == L'\\') { ++it; ++backslashes; }
        if (it == w.end()) {
            out.append(backslashes * 2, L'\\');
            break;
        } else if (*it == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
        } else {
            out.append(backslashes, L'\\');
            out.push_back(*it);
        }
    }
    out.push_back(L'"');
    return out;
}

std::string hex_encode(const uint8_t* bytes, size_t len) {
    static const char* lut = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        out.push_back(lut[(bytes[i] >> 4) & 0xF]);
        out.push_back(lut[bytes[i] & 0xF]);
    }
    return out;
}

std::vector<uint8_t> win_bcrypt_hash(LPCWSTR alg_id, const uint8_t* data, size_t len) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    DWORD hash_len = 0, cb_data = 0;
    std::vector<uint8_t> digest;
    if (BCryptOpenAlgorithmProvider(&hAlg, alg_id, nullptr, 0) == 0) {
        if (BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, (PUCHAR)&hash_len, sizeof(DWORD), &cb_data, 0) == 0) {
            digest.resize(hash_len);
            if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) == 0) {
                BCryptHashData(hHash, (PUCHAR)data, (ULONG)len, 0);
                BCryptFinishHash(hHash, digest.data(), hash_len, 0);
                BCryptDestroyHash(hHash);
            }
        }
        BCryptCloseAlgorithmProvider(hAlg, 0);
    }
    return digest;
}
#else
std::string hex_encode(const uint8_t* bytes, size_t len) {
    static const char* lut = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        out.push_back(lut[(bytes[i] >> 4) & 0xF]);
        out.push_back(lut[bytes[i] & 0xF]);
    }
    return out;
}
#endif

} // namespace

// ---------- HTTP ----------

#ifdef _WIN32
static HttpResponse winhttp_exec(
    const std::string& method,
    const std::string& url,
    const std::string& body,
    const std::map<std::string, std::string>& headers,
    const fs::path* dest_file,
    const std::function<void(uint64_t, uint64_t)>& on_progress
) {
    HttpResponse res;
    std::wstring wurl = to_wide(url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[512]{};
    wchar_t path[2048]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 512;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;

    if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &uc)) {
        res.error = "Invalid URL: " + url;
        return res;
    }

    HINTERNET hSession = WinHttpOpen(L"TarnLauncher/2.2.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        res.error = "WinHttpOpen failed";
        return res;
    }
    WinHttpSetTimeouts(hSession, 15000, 15000, 30000, 60000);

    HINTERNET hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        res.error = "WinHttpConnect failed for " + url;
        return res;
    }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    std::wstring wmethod = to_wide(method);
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, wmethod.c_str(), path, nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        res.error = "WinHttpOpenRequest failed";
        return res;
    }

    DWORD redirect_policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirect_policy, sizeof(redirect_policy));

    std::wstring hdrs;
    for (const auto& [k, v] : headers) {
        hdrs += to_wide(k) + L": " + to_wide(v) + L"\r\n";
    }
    if (!hdrs.empty()) {
        WinHttpAddRequestHeaders(hRequest, hdrs.c_str(), (DWORD)hdrs.size(), WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    BOOL ok = WinHttpSendRequest(
        hRequest,
        WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)body.data(),
        (DWORD)body.size(),
        (DWORD)body.size(),
        0
    );
    if (ok) ok = WinHttpReceiveResponse(hRequest, nullptr);
    if (!ok) {
        res.error = "HTTP request failed for " + url + " (err " + std::to_string(GetLastError()) + ")";
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return res;
    }

    DWORD status = 0, status_sz = sizeof(status);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_sz, WINHTTP_NO_HEADER_INDEX);
    res.status = (int)status;

    uint64_t total_len = 0;
    wchar_t cl_buf[64]{};
    DWORD cl_sz = sizeof(cl_buf);
    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                            cl_buf, &cl_sz, WINHTTP_NO_HEADER_INDEX)) {
        try { total_len = std::stoull(to_utf8(cl_buf)); } catch (...) {}
    }

    std::ofstream ofs;
    fs::path tmp_path;
    if (dest_file) {
        std::error_code ec;
        if (dest_file->has_parent_path()) fs::create_directories(dest_file->parent_path(), ec);
        tmp_path = *dest_file;
        tmp_path += ".part";
        ofs.open(tmp_path, std::ios::binary);
        if (!ofs) {
            res.error = "Failed opening output file " + tmp_path.string();
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            return res;
        }
    }

    uint64_t downloaded = 0;
    std::vector<char> buf(65536);
    while (true) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &avail) || avail == 0) break;
        DWORD to_read = (std::min)((DWORD)buf.size(), avail);
        DWORD got = 0;
        if (!WinHttpReadData(hRequest, buf.data(), to_read, &got) || got == 0) break;
        if (dest_file) {
            ofs.write(buf.data(), got);
        } else {
            res.body.append(buf.data(), got);
        }
        downloaded += got;
        if (on_progress) on_progress(downloaded, total_len);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (dest_file) {
        ofs.close();
        if (res.status < 200 || res.status >= 300) {
            std::error_code ec;
            fs::remove(tmp_path, ec);
            res.error = "HTTP " + std::to_string(res.status) + " downloading " + url;
        } else {
            std::error_code ec;
            fs::rename(tmp_path, *dest_file, ec);
            if (ec) {
                fs::copy_file(tmp_path, *dest_file, fs::copy_options::overwrite_existing, ec);
                fs::remove(tmp_path, ec);
            }
        }
    }
    return res;
}

HttpResponse http_request(const std::string& method, const std::string& url,
                          const std::string& body, const std::map<std::string, std::string>& headers) {
    return winhttp_exec(method, url, body, headers, nullptr, nullptr);
}

bool http_download_file(const std::string& url, const fs::path& dest, std::string& error_out,
                        const std::function<void(uint64_t, uint64_t)>& on_progress) {
    auto r = winhttp_exec("GET", url, "", {}, &dest, on_progress);
    if (!r.error.empty()) {
        error_out = r.error;
        return false;
    }
    return r.status >= 200 && r.status < 300;
}

#else
// macOS / Linux via libcurl
struct CurlWriteCtx {
    std::string* str = nullptr;
    std::ofstream* file = nullptr;
    uint64_t downloaded = 0;
    const std::function<void(uint64_t, uint64_t)>* on_progress = nullptr;
    uint64_t total = 0;
};

static size_t curl_write_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<CurlWriteCtx*>(userdata);
    size_t n = size * nmemb;
    if (ctx->file) ctx->file->write(ptr, n);
    else if (ctx->str) ctx->str->append(ptr, n);
    ctx->downloaded += n;
    return n;
}

static int curl_prog_cb(void* userdata, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) {
    auto* ctx = static_cast<CurlWriteCtx*>(userdata);
    if (ctx->on_progress && *ctx->on_progress) {
        (*ctx->on_progress)((uint64_t)dlnow, (uint64_t)dltotal);
    }
    return 0;
}

static HttpResponse curl_exec(
    const std::string& method,
    const std::string& url,
    const std::string& body,
    const std::map<std::string, std::string>& headers,
    const fs::path* dest_file,
    const std::function<void(uint64_t, uint64_t)>& on_progress
) {
    HttpResponse res;
    CURL* curl = curl_easy_init();
    if (!curl) { res.error = "curl_easy_init failed"; return res; }

    CurlWriteCtx ctx;
    std::ofstream ofs;
    fs::path tmp_path;
    if (dest_file) {
        std::error_code ec;
        if (dest_file->has_parent_path()) fs::create_directories(dest_file->parent_path(), ec);
        tmp_path = *dest_file;
        tmp_path += ".part";
        ofs.open(tmp_path, std::ios::binary);
        ctx.file = &ofs;
    } else {
        ctx.str = &res.body;
    }
    ctx.on_progress = &on_progress;

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "TarnLauncher/2.2.0");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    if (on_progress) {
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curl_prog_cb);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &ctx);
    }
    if (method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body.size());
    } else if (method != "GET") {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
        if (!body.empty()) {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body.size());
        }
    }

    struct curl_slist* list = nullptr;
    for (const auto& [k, v] : headers) {
        list = curl_slist_append(list, (k + ": " + v).c_str());
    }
    if (list) curl_easy_setopt(curl, CURLOPT_HTTPHEADER, list);

    CURLcode code = curl_easy_perform(curl);
    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    res.status = (int)http_code;

    if (list) curl_slist_free_all(list);
    curl_easy_cleanup(curl);

    if (code != CURLE_OK) {
        res.error = std::string("curl error: ") + curl_easy_strerror(code);
        if (dest_file) { ofs.close(); std::error_code ec; fs::remove(tmp_path, ec); }
        return res;
    }

    if (dest_file) {
        ofs.close();
        if (res.status < 200 || res.status >= 300) {
            std::error_code ec;
            fs::remove(tmp_path, ec);
            res.error = "HTTP " + std::to_string(res.status) + " downloading " + url;
        } else {
            std::error_code ec;
            fs::rename(tmp_path, *dest_file, ec);
        }
    }
    return res;
}

HttpResponse http_request(const std::string& method, const std::string& url,
                          const std::string& body, const std::map<std::string, std::string>& headers) {
    return curl_exec(method, url, body, headers, nullptr, nullptr);
}

bool http_download_file(const std::string& url, const fs::path& dest, std::string& error_out,
                        const std::function<void(uint64_t, uint64_t)>& on_progress) {
    auto r = curl_exec("GET", url, "", {}, &dest, on_progress);
    if (!r.error.empty()) { error_out = r.error; return false; }
    return r.status >= 200 && r.status < 300;
}
#endif

// ---------- Crypto & Encoding ----------

std::vector<uint8_t> sha1_bytes(const uint8_t* data, size_t len) {
#ifdef _WIN32
    return win_bcrypt_hash(BCRYPT_SHA1_ALGORITHM, data, len);
#elif defined(__APPLE__)
    std::vector<uint8_t> d(CC_SHA1_DIGEST_LENGTH);
    CC_SHA1(data, (CC_LONG)len, d.data());
    return d;
#else
    std::vector<uint8_t> d(SHA_DIGEST_LENGTH);
    SHA1(data, len, d.data());
    return d;
#endif
}

std::string sha1_hex(const uint8_t* data, size_t len) {
    auto d = sha1_bytes(data, len);
    return hex_encode(d.data(), d.size());
}

std::string sha1_file_hex(const fs::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return "";
    std::vector<uint8_t> buf((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    return sha1_hex(buf.data(), buf.size());
}

std::vector<uint8_t> md5_bytes(const uint8_t* data, size_t len) {
#ifdef _WIN32
    return win_bcrypt_hash(BCRYPT_MD5_ALGORITHM, data, len);
#elif defined(__APPLE__)
    std::vector<uint8_t> d(CC_MD5_DIGEST_LENGTH);
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CC_MD5(data, (CC_LONG)len, d.data());
    #pragma clang diagnostic pop
    return d;
#else
    std::vector<uint8_t> d(MD5_DIGEST_LENGTH);
    MD5(data, len, d.data());
    return d;
#endif
}

std::string md5_hex(const uint8_t* data, size_t len) {
    auto d = md5_bytes(data, len);
    return hex_encode(d.data(), d.size());
}

std::string base64_encode(const uint8_t* data, size_t len) {
    static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = (uint32_t)data[i] << 16;
        if (i + 1 < len) v |= (uint32_t)data[i + 1] << 8;
        if (i + 2 < len) v |= (uint32_t)data[i + 2];
        out.push_back(b64[(v >> 18) & 0x3F]);
        out.push_back(b64[(v >> 12) & 0x3F]);
        out.push_back(i + 1 < len ? b64[(v >> 6) & 0x3F] : '=');
        out.push_back(i + 2 < len ? b64[v & 0x3F] : '=');
    }
    return out;
}

std::string base64_decode(const std::string& b64) {
    static const int8_t T[256] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
        52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-1,-1,-1,
        -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
        15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
        41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
    };
    std::string out;
    out.reserve((b64.size() * 3) / 4);
    int val = 0, valb = -8;
    for (unsigned char c : b64) {
        if (c == '=') break;
        int d = T[c];
        if (d == -1) continue;
        val = (val << 6) + d;
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<char>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return out;
}

std::string url_encode(const std::string& s) {
    std::ostringstream oss;
    oss << std::hex << std::uppercase;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            oss << c;
        } else {
            oss << '%' << std::setw(2) << std::setfill('0') << (int)c;
        }
    }
    return oss.str();
}

std::string uuid_v4() {
    std::random_device rd;
    uint8_t b[16];
    for (int i = 0; i < 16; ++i) b[i] = (uint8_t)(rd() & 0xFF);
    b[6] = (b[6] & 0x0F) | 0x40;
    b[8] = (b[8] & 0x3F) | 0x80;
    char buf[40];
    std::snprintf(buf, sizeof(buf),
                  "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
                  b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return buf;
}

std::string offline_uuid(const std::string& username) {
    std::string input = "OfflinePlayer:" + username;
    auto b = md5_bytes(reinterpret_cast<const uint8_t*>(input.data()), input.size());
    if (b.size() < 16) return uuid_v4();
    b[6] = (b[6] & 0x0F) | 0x30;
    b[8] = (b[8] & 0x3F) | 0x80;
    char buf[40];
    std::snprintf(buf, sizeof(buf),
                  "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
                  b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return buf;
}

std::string iso8601_now() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_utc{};
#ifdef _WIN32
    gmtime_s(&tm_utc, &t);
#else
    gmtime_r(&t, &tm_utc);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_utc);
    return buf;
}

std::string random_username() {
    static const char* adj[] = {"Slate","Moss","Frost","Cedar","Ash","Flint","Drift","Birch","Pine","Crisp","Stone","Dusk","Creek","Ridge","Quartz","Cloud","Shale","Alder","Brook","Vale"};
    static const char* noun[] = {"Fox","Wren","Warden","Strider","Crafter","Lynx","Walker","Miner","Scout","Crow","Hound","Moth","Badger","Golem","Hawk","Otter","Finch","Rover","Drake","Bear"};
    std::random_device rd;
    return std::string(adj[rd() % 20]) + noun[rd() % 20] + std::to_string(10 + (rd() % 989));
}

// ---------- OS Paths, LAN IP, Dialogs, Open ----------

fs::path current_executable_path() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH * 4);
    return fs::path(std::wstring(buf, len));
#elif defined(__APPLE__)
    char buf[4096]{};
    uint32_t sz = sizeof(buf);
    if (_NSGetExecutablePath(buf, &sz) == 0) return fs::weakly_canonical(buf);
    return fs::current_path();
#else
    return fs::read_symlink("/proc/self/exe");
#endif
}

fs::path user_data_dir() {
#ifdef _WIN32
    wchar_t* path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &path))) {
        fs::path res(path);
        CoTaskMemFree(path);
        return res;
    }
    return fs::current_path();
#elif defined(__APPLE__)
    const char* home = std::getenv("HOME");
    return home ? fs::path(home) / "Library/Application Support" : fs::current_path();
#else
    const char* xdg = std::getenv("XDG_DATA_HOME");
    if (xdg && *xdg) return fs::path(xdg);
    const char* home = std::getenv("HOME");
    return home ? fs::path(home) / ".local/share" : fs::current_path();
#endif
}

std::string current_os_name() {
#ifdef _WIN32
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#else
    return "linux";
#endif
}

std::string detect_lan_ip() {
#ifdef _WIN32
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET) return "127.0.0.1";
    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(80);
    inet_pton(AF_INET, "8.8.8.8", &dst.sin_addr);
    std::string out = "127.0.0.1";
    if (connect(s, (sockaddr*)&dst, sizeof(dst)) == 0) {
        sockaddr_in local{};
        int len = sizeof(local);
        if (getsockname(s, (sockaddr*)&local, &len) == 0) {
            char ip[64]{};
            if (inet_ntop(AF_INET, &local.sin_addr, ip, sizeof(ip))) out = ip;
        }
    }
    closesocket(s);
    return out;
#else
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return "127.0.0.1";
    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(80);
    inet_pton(AF_INET, "8.8.8.8", &dst.sin_addr);
    std::string out = "127.0.0.1";
    if (connect(s, (sockaddr*)&dst, sizeof(dst)) == 0) {
        sockaddr_in local{};
        socklen_t len = sizeof(local);
        if (getsockname(s, (sockaddr*)&local, &len) == 0) {
            char ip[64]{};
            if (inet_ntop(AF_INET, &local.sin_addr, ip, sizeof(ip))) out = ip;
        }
    }
    close(s);
    return out;
#endif
}

bool is_tcp_port_available(uint16_t port) {
#ifdef _WIN32
    auto can_bind_v6 = [&]() -> bool {
        SOCKET s = socket(AF_INET6, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) return true; // IPv6 disabled on host; rely on IPv4 check
        DWORD no = 0;
        setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char*>(&no), sizeof(no));
        BOOL excl = TRUE;
        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&excl), sizeof(excl));
        sockaddr_in6 addr{};
        addr.sin6_family = AF_INET6;
        addr.sin6_addr = in6addr_any;
        addr.sin6_port = htons(port);
        bool ok = (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
        int err = ok ? 0 : WSAGetLastError();
        closesocket(s);
        return ok || (err != WSAEADDRINUSE && err != WSAEACCES);
    };
    auto can_bind_v4 = [&]() -> bool {
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) return true;
        BOOL excl = TRUE;
        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&excl), sizeof(excl));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(port);
        bool ok = (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
        int err = ok ? 0 : WSAGetLastError();
        closesocket(s);
        return ok || (err != WSAEADDRINUSE && err != WSAEACCES);
    };
    return can_bind_v6() && can_bind_v4();
#else
    auto can_bind_v6 = [&]() -> bool {
        int s = socket(AF_INET6, SOCK_STREAM, 0);
        if (s < 0) return true;
        int no = 0;
        setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, &no, sizeof(no));
        sockaddr_in6 addr{};
        addr.sin6_family = AF_INET6;
        addr.sin6_addr = in6addr_any;
        addr.sin6_port = htons(port);
        bool ok = (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
        int err = ok ? 0 : errno;
        close(s);
        return ok || err != EADDRINUSE;
    };
    auto can_bind_v4 = [&]() -> bool {
        int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) return true;
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(port);
        bool ok = (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
        int err = ok ? 0 : errno;
        close(s);
        return ok || err != EADDRINUSE;
    };
    return can_bind_v6() && can_bind_v4();
#endif
}

void open_path(const fs::path& path) {
#ifdef _WIN32
    ShellExecuteW(nullptr, L"open", path.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    std::string cmd = "open \"" + path.string() + "\" &";
    std::system(cmd.c_str());
#else
    std::string cmd = "xdg-open \"" + path.string() + "\" &";
    std::system(cmd.c_str());
#endif
}

void open_url(const std::string& url) {
    if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) return;
#ifdef _WIN32
    ShellExecuteW(nullptr, L"open", to_wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    std::string cmd = "open \"" + url + "\" &";
    std::system(cmd.c_str());
#else
    std::string cmd = "xdg-open \"" + url + "\" &";
    std::system(cmd.c_str());
#endif
}

std::vector<fs::path> pick_files_dialog(
    const std::string& title,
    const std::string& filter_label,
    const std::vector<std::string>& extensions,
    bool multi
) {
    std::vector<fs::path> result;
#ifdef _WIN32
    std::wstring pattern;
    for (size_t i = 0; i < extensions.size(); ++i) {
        if (i > 0) pattern += L";";
        pattern += L"*." + to_wide(extensions[i]);
    }
    std::wstring filter = to_wide(filter_label) + L" (" + pattern + L")";
    filter.push_back(L'\0');
    filter += pattern;
    filter.push_back(L'\0');
    filter += L"All Files (*.*)";
    filter.push_back(L'\0');
    filter += L"*.*";
    filter.push_back(L'\0');
    filter.push_back(L'\0');

    std::vector<wchar_t> buf(65536, L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = (DWORD)buf.size();
    std::wstring wtitle = to_wide(title);
    ofn.lpstrTitle = wtitle.c_str();
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (multi) ofn.Flags |= OFN_ALLOWMULTISELECT;

    if (GetOpenFileNameW(&ofn)) {
        const wchar_t* p = buf.data();
        std::wstring first(p);
        p += first.size() + 1;
        if (*p == L'\0') {
            result.emplace_back(first);
        } else {
            fs::path dir(first);
            while (*p) {
                std::wstring fname(p);
                result.push_back(dir / fname);
                p += fname.size() + 1;
            }
        }
    }
#elif defined(__APPLE__)
    std::string ext_list;
    for (size_t i = 0; i < extensions.size(); ++i) {
        if (i > 0) ext_list += ", ";
        ext_list += "\"" + extensions[i] + "\"";
    }
    std::string script = "osascript -e 'set fs to choose file with prompt \"" + title + "\"";
    if (!ext_list.empty()) script += " of type {" + ext_list + "}";
    if (multi) script += " with multiple selections allowed";
    script += "' -e 'set out to \"\"' -e 'if class of fs is list then' -e 'repeat with f in fs' -e 'set out to out & POSIX path of f & linefeed' -e 'end repeat' -e 'else' -e 'set out to POSIX path of fs' -e 'end if' -e 'return out'";
    FILE* pipe = popen(script.c_str(), "r");
    if (pipe) {
        char line[2048];
        while (fgets(line, sizeof(line), pipe)) {
            std::string s(line);
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
            if (!s.empty()) result.emplace_back(s);
        }
        pclose(pipe);
    }
#endif
    return result;
}

bool copy_text_to_clipboard(const std::string& text) {
#ifdef _WIN32
    std::wstring w = to_wide(text);
    size_t bytes = (w.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hMem) return false;
    void* ptr = GlobalLock(hMem);
    if (!ptr) {
        GlobalFree(hMem);
        return false;
    }
    std::memcpy(ptr, w.c_str(), bytes);
    GlobalUnlock(hMem);

    bool opened = false;
    for (int attempt = 0; attempt < 8; ++attempt) {
        if (OpenClipboard(nullptr)) {
            opened = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    if (!opened) {
        GlobalFree(hMem);
        return false;
    }
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, hMem)) {
        CloseClipboard();
        GlobalFree(hMem);
        return false;
    }
    CloseClipboard();
    return true;
#elif defined(__APPLE__)
    FILE* pipe = popen("pbcopy", "w");
    if (!pipe) return false;
    size_t written = fwrite(text.data(), 1, text.size(), pipe);
    int rc = pclose(pipe);
    return written == text.size() && rc == 0;
#else
    const char* cmds[] = {"wl-copy", "xclip -selection clipboard", "xsel --clipboard --input"};
    for (const char* cmd : cmds) {
        FILE* pipe = popen(cmd, "w");
        if (!pipe) continue;
        size_t written = fwrite(text.data(), 1, text.size(), pipe);
        if (pclose(pipe) == 0 && written == text.size()) return true;
    }
    return false;
#endif
}

bool copy_png_to_clipboard(const fs::path& png_path) {
#ifdef _WIN32
    static ULONG_PTR gdiplus_token = 0;
    static std::once_flag init_flag;
    std::call_once(init_flag, []() {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&gdiplus_token, &input, nullptr);
    });
    std::unique_ptr<Gdiplus::Bitmap> bmp(Gdiplus::Bitmap::FromFile(png_path.wstring().c_str()));
    if (!bmp || bmp->GetLastStatus() != Gdiplus::Ok) return false;
    HBITMAP hbm = nullptr;
    if (bmp->GetHBITMAP(Gdiplus::Color(0, 0, 0), &hbm) != Gdiplus::Ok || !hbm) return false;

    DIBSECTION ds{};
    if (!GetObject(hbm, sizeof(ds), &ds)) { DeleteObject(hbm); return false; }

    BITMAPINFOHEADER bih = ds.dsBmih;
    bih.biCompression = BI_RGB;
    DWORD img_bytes = bih.biSizeImage ? bih.biSizeImage : (DWORD)(bih.biWidth * std::abs(bih.biHeight) * (bih.biBitCount / 8));
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + img_bytes);
    if (!hMem) { DeleteObject(hbm); return false; }
    void* ptr = GlobalLock(hMem);
    std::memcpy(ptr, &bih, sizeof(BITMAPINFOHEADER));
    HDC hdc = GetDC(nullptr);
    GetDIBits(hdc, hbm, 0, std::abs(bih.biHeight), (uint8_t*)ptr + sizeof(BITMAPINFOHEADER), (BITMAPINFO*)ptr, DIB_RGB_COLORS);
    ReleaseDC(nullptr, hdc);
    GlobalUnlock(hMem);
    DeleteObject(hbm);

    if (OpenClipboard(nullptr)) {
        EmptyClipboard();
        SetClipboardData(CF_DIB, hMem);
        CloseClipboard();
        return true;
    }
    GlobalFree(hMem);
    return false;
#elif defined(__APPLE__)
    std::string cmd = "osascript -e 'set the clipboard to (read (POSIX file \"" + png_path.string() + "\") as «class PNGf»)'";
    return std::system(cmd.c_str()) == 0;
#else
    return false;
#endif
}

// ---------- ZIP (miniz) ----------

bool extract_zip(const fs::path& zip_path, const fs::path& dest_dir,
                 const std::vector<std::string>& exclude_prefixes, std::string& error_out) {
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_file(&zip, zip_path.string().c_str(), 0)) {
        error_out = "Failed opening zip: " + zip_path.string();
        return false;
    }
    mz_uint count = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat st{};
        if (!mz_zip_reader_file_stat(&zip, i, &st)) continue;
        std::string name(st.m_filename);
        if (name.find("..") != std::string::npos || (!name.empty() && name[0] == '/')) continue;
        bool skip = false;
        for (const auto& ex : exclude_prefixes) {
            if (name.rfind(ex, 0) == 0) { skip = true; break; }
        }
        if (skip) continue;

        fs::path out_path = dest_dir / fs::path(name);
        std::error_code ec;
        if (mz_zip_reader_is_file_a_directory(&zip, i)) {
            fs::create_directories(out_path, ec);
        } else {
            if (out_path.has_parent_path()) fs::create_directories(out_path.parent_path(), ec);
            if (!mz_zip_reader_extract_to_file(&zip, i, out_path.string().c_str(), 0)) {
                mz_zip_reader_end(&zip);
                error_out = "Failed extracting " + name;
                return false;
            }
        }
    }
    mz_zip_reader_end(&zip);
    return true;
}

std::optional<std::string> read_zip_entry_text(const fs::path& zip_path, const std::string& entry_name) {
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_file(&zip, zip_path.string().c_str(), 0)) return std::nullopt;
    size_t sz = 0;
    void* ptr = mz_zip_reader_extract_file_to_heap(&zip, entry_name.c_str(), &sz, 0);
    mz_zip_reader_end(&zip);
    if (!ptr) return std::nullopt;
    std::string out(static_cast<const char*>(ptr), sz);
    mz_free(ptr);
    return out;
}

// ---------- Processes ----------

ProcessCaptureResult run_process_capture(const std::string& exe, const std::vector<std::string>& args, const fs::path& cwd) {
    ProcessCaptureResult res;
    std::string err;
    std::mutex m;
    ManagedProcess proc;
    std::atomic<bool> done{false};
    int code = -1;
    bool ok = proc.start(
        exe, args, cwd,
        [&](const std::string& stream, const std::string& line) {
            std::lock_guard<std::mutex> lk(m);
            if (stream == "stderr") res.stderr_str += line + "\n";
            else res.stdout_str += line + "\n";
        },
        [&](int c) { code = c; done = true; },
        err
    );
    if (!ok) {
        res.stderr_str = err;
        return res;
    }
    while (!done.load()) std::this_thread::sleep_for(std::chrono::milliseconds(15));
    res.exit_code = code;
    return res;
}

#ifdef _WIN32
struct ManagedProcess::Impl {
    HANDLE hProcess = nullptr;
    HANDLE hStdinWrite = nullptr;
    std::mutex stdin_mu;
    std::shared_ptr<std::atomic<bool>> stdout_done = std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<std::atomic<bool>> stderr_done = std::make_shared<std::atomic<bool>>(false);
    std::thread stdout_thr;
    std::thread stderr_thr;
    std::thread wait_thr;
};

static void pump_win_pipe(HANDLE hRead, const std::string& stream_name,
                          std::function<void(const std::string&, const std::string&)> cb,
                          std::shared_ptr<std::atomic<bool>> done_flag) {
    char buf[4096];
    std::string acc;
    DWORD got = 0;
    while (ReadFile(hRead, buf, sizeof(buf), &got, nullptr) && got > 0) {
        acc.append(buf, got);
        size_t pos = 0;
        while ((pos = acc.find('\n')) != std::string::npos) {
            std::string line = acc.substr(0, pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (cb) cb(stream_name, line);
            acc.erase(0, pos + 1);
        }
    }
    if (!acc.empty() && cb) cb(stream_name, acc);
    CloseHandle(hRead);
    if (done_flag) done_flag->store(true);
}

static HANDLE get_kill_on_close_job() {
    static HANDLE job = []() -> HANDLE {
        HANDLE h = CreateJobObjectW(nullptr, nullptr);
        if (!h) return nullptr;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(h, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli))) {
            CloseHandle(h);
            return nullptr;
        }
        return h;
    }();
    return job;
}

static void join_or_detach(std::thread& t) {
    if (!t.joinable()) return;
    if (t.get_id() == std::this_thread::get_id()) t.detach();
    else t.join();
}

static void stop_win_pipe_thread(std::thread& t, const std::shared_ptr<std::atomic<bool>>& done) {
    if (!t.joinable()) return;
    if (t.get_id() == std::this_thread::get_id()) {
        t.detach();
        return;
    }
    for (int i = 0; i < 20 && (!done || !done->load()); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (done && !done->load()) {
        HANDLE hThr = static_cast<HANDLE>(t.native_handle());
        for (int i = 0; i < 15 && !done->load(); ++i) {
            CancelSynchronousIo(hThr);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    if (!done || done->load()) t.join();
    else t.detach();
}

ManagedProcess::ManagedProcess() = default;

ManagedProcess::~ManagedProcess() {
    kill();
    if (impl_) {
        join_or_detach(impl_->wait_thr);
        stop_win_pipe_thread(impl_->stdout_thr, impl_->stdout_done);
        stop_win_pipe_thread(impl_->stderr_thr, impl_->stderr_done);
        if (impl_->hStdinWrite) CloseHandle(impl_->hStdinWrite);
        if (impl_->hProcess) CloseHandle(impl_->hProcess);
    }
}

bool ManagedProcess::start(
    const std::string& exe,
    const std::vector<std::string>& args,
    const fs::path& cwd,
    std::function<void(const std::string&, const std::string&)> on_line,
    std::function<void(int)> on_exit,
    std::string& error_out,
    bool kill_with_parent
) {
    static std::mutex spawn_mu;

    HANDLE outR = nullptr, outW = nullptr, errR = nullptr, errW = nullptr, inR = nullptr, inW = nullptr;
    PROCESS_INFORMATION pi{};
    BOOL ok = FALSE;
    DWORD last_err = 0;

    std::wstring cmdline = quote_win_arg(exe);
    for (const auto& a : args) {
        cmdline += L" ";
        cmdline += quote_win_arg(a);
    }
    std::wstring wcwd = cwd.empty() ? L"" : cwd.wstring();

    {
        std::lock_guard<std::mutex> spawn_lk(spawn_mu);
        SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        if (!CreatePipe(&outR, &outW, &sa, 0) || !CreatePipe(&errR, &errW, &sa, 0) || !CreatePipe(&inR, &inW, &sa, 0)) {
            if (outR) CloseHandle(outR);
            if (outW) CloseHandle(outW);
            if (errR) CloseHandle(errR);
            if (errW) CloseHandle(errW);
            if (inR) CloseHandle(inR);
            if (inW) CloseHandle(inW);
            error_out = "CreatePipe failed";
            return false;
        }
        SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(errR, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOEXW siex{};
        siex.StartupInfo.cb = sizeof(siex);
        siex.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        siex.StartupInfo.hStdOutput = outW;
        siex.StartupInfo.hStdError = errW;
        siex.StartupInfo.hStdInput = inR;

        HANDLE inherit_handles[3] = {outW, errW, inR};
        SIZE_T attr_size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
        std::vector<uint8_t> attr_buf(attr_size);
        LPPROC_THREAD_ATTRIBUTE_LIST attr_list = nullptr;
        DWORD creation_flags = CREATE_NO_WINDOW;
        if (attr_size > 0) {
            attr_list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_buf.data());
            if (InitializeProcThreadAttributeList(attr_list, 1, 0, &attr_size)) {
                if (UpdateProcThreadAttribute(attr_list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                              inherit_handles, sizeof(inherit_handles), nullptr, nullptr)) {
                    siex.lpAttributeList = attr_list;
                    creation_flags |= EXTENDED_STARTUPINFO_PRESENT;
                } else {
                    DeleteProcThreadAttributeList(attr_list);
                    attr_list = nullptr;
                }
            } else {
                attr_list = nullptr;
            }
        }
        if (!attr_list) {
            siex.StartupInfo.cb = sizeof(STARTUPINFOW);
        }

        ok = CreateProcessW(
            nullptr, cmdline.data(), nullptr, nullptr, TRUE,
            creation_flags, nullptr,
            wcwd.empty() ? nullptr : wcwd.c_str(),
            &siex.StartupInfo, &pi
        );
        if (!ok) last_err = GetLastError();
        if (attr_list) DeleteProcThreadAttributeList(attr_list);

        CloseHandle(outW);
        CloseHandle(errW);
        CloseHandle(inR);
    }

    if (!ok) {
        CloseHandle(outR);
        CloseHandle(errR);
        CloseHandle(inW);
        error_out = "CreateProcess failed for " + exe + " (err " + std::to_string(last_err) + ")";
        return false;
    }
    if (kill_with_parent) {
        if (HANDLE job = get_kill_on_close_job()) {
            AssignProcessToJobObject(job, pi.hProcess);
        }
    }
    CloseHandle(pi.hThread);

    impl_ = std::make_unique<Impl>();
    impl_->hProcess = pi.hProcess;
    impl_->hStdinWrite = inW;
    pid_.store((uint32_t)pi.dwProcessId);
    running_.store(true);

    HANDLE hProc = pi.hProcess;
    impl_->stdout_thr = std::thread(pump_win_pipe, outR, "stdout", on_line, impl_->stdout_done);
    impl_->stderr_thr = std::thread(pump_win_pipe, errR, "stderr", on_line, impl_->stderr_done);
    impl_->wait_thr = std::thread([this, hProc, on_exit]() {
        WaitForSingleObject(hProc, INFINITE);
        DWORD exit_code = 0;
        GetExitCodeProcess(hProc, &exit_code);
        running_.store(false);
        // on_exit may drop the last shared_ptr<ManagedProcess>, so touch nothing in `this` after calling it
        if (on_exit) on_exit((int)exit_code);
    });
    return true;
}

bool ManagedProcess::write_stdin(const std::string& text) {
    if (!impl_ || !impl_->hStdinWrite || !running_.load()) return false;
    std::lock_guard<std::mutex> lk(impl_->stdin_mu);
    DWORD written = 0;
    return WriteFile(impl_->hStdinWrite, text.data(), (DWORD)text.size(), &written, nullptr) != 0;
}

void ManagedProcess::kill() {
    if (impl_ && impl_->hProcess && running_.load()) {
        TerminateProcess(impl_->hProcess, 1);
    }
}

#else
// POSIX (macOS & Linux)
struct ManagedProcess::Impl {
    pid_t child_pid = -1;
    int stdin_fd = -1;
    std::mutex stdin_mu;
    std::thread stdout_thr;
    std::thread stderr_thr;
    std::thread wait_thr;
};

static void pump_posix_fd(int fd, const std::string& stream_name,
                          std::function<void(const std::string&, const std::string&)> cb) {
    char buf[4096];
    std::string acc;
    ssize_t got = 0;
    while ((got = read(fd, buf, sizeof(buf))) > 0) {
        acc.append(buf, (size_t)got);
        size_t pos = 0;
        while ((pos = acc.find('\n')) != std::string::npos) {
            std::string line = acc.substr(0, pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (cb) cb(stream_name, line);
            acc.erase(0, pos + 1);
        }
    }
    if (!acc.empty() && cb) cb(stream_name, acc);
    close(fd);
}

static void join_or_detach(std::thread& t) {
    if (!t.joinable()) return;
    if (t.get_id() == std::this_thread::get_id()) t.detach();
    else t.join();
}

ManagedProcess::ManagedProcess() = default;

ManagedProcess::~ManagedProcess() {
    kill();
    if (impl_) {
        join_or_detach(impl_->wait_thr);
        join_or_detach(impl_->stdout_thr);
        join_or_detach(impl_->stderr_thr);
        if (impl_->stdin_fd >= 0) close(impl_->stdin_fd);
    }
}

bool ManagedProcess::start(
    const std::string& exe,
    const std::vector<std::string>& args,
    const fs::path& cwd,
    std::function<void(const std::string&, const std::string&)> on_line,
    std::function<void(int)> on_exit,
    std::string& error_out,
    bool /*kill_with_parent*/
) {
    int out_p[2], err_p[2], in_p[2];
    if (pipe(out_p) != 0 || pipe(err_p) != 0 || pipe(in_p) != 0) {
        error_out = "pipe() failed";
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        error_out = "fork() failed";
        return false;
    }
    if (pid == 0) {
        dup2(out_p[1], STDOUT_FILENO);
        dup2(err_p[1], STDERR_FILENO);
        dup2(in_p[0], STDIN_FILENO);
        close(out_p[0]); close(out_p[1]);
        close(err_p[0]); close(err_p[1]);
        close(in_p[0]);  close(in_p[1]);
        if (!cwd.empty()) (void)chdir(cwd.c_str());

        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(exe.c_str()));
        for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execvp(exe.c_str(), argv.data());
        _exit(127);
    }

    close(out_p[1]);
    close(err_p[1]);
    close(in_p[0]);

    impl_ = std::make_unique<Impl>();
    impl_->child_pid = pid;
    impl_->stdin_fd = in_p[1];
    pid_.store((uint32_t)pid);
    running_.store(true);

    impl_->stdout_thr = std::thread(pump_posix_fd, out_p[0], "stdout", on_line);
    impl_->stderr_thr = std::thread(pump_posix_fd, err_p[0], "stderr", on_line);
    impl_->wait_thr = std::thread([this, pid, on_exit]() {
        int status = 0;
        waitpid(pid, &status, 0);
        int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        running_.store(false);
        if (on_exit) on_exit(code);
    });
    return true;
}

bool ManagedProcess::write_stdin(const std::string& text) {
    if (!impl_ || impl_->stdin_fd < 0 || !running_.load()) return false;
    std::lock_guard<std::mutex> lk(impl_->stdin_mu);
    return write(impl_->stdin_fd, text.data(), text.size()) > 0;
}

void ManagedProcess::kill() {
    if (impl_ && impl_->child_pid > 0 && running_.load()) {
        ::kill(impl_->child_pid, SIGKILL);
    }
}
#endif

} // namespace tarn::plat
