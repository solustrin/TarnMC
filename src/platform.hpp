#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tarn::plat {

namespace fs = std::filesystem;

struct HttpResponse {
    int status = 0;
    std::string body;
    std::string error;
};

// Networking (WinHTTP on Windows, libcurl on macOS/Linux)
HttpResponse http_request(
    const std::string& method,
    const std::string& url,
    const std::string& body = "",
    const std::map<std::string, std::string>& headers = {}
);

bool http_download_file(
    const std::string& url,
    const fs::path& dest,
    std::string& error_out,
    const std::function<void(uint64_t downloaded, uint64_t total)>& on_progress = nullptr
);

// Crypto & Encoding
std::vector<uint8_t> sha1_bytes(const uint8_t* data, size_t len);
std::string sha1_hex(const uint8_t* data, size_t len);
std::string sha1_file_hex(const fs::path& path);
std::string md5_hex(const uint8_t* data, size_t len);
std::vector<uint8_t> md5_bytes(const uint8_t* data, size_t len);
std::string base64_encode(const uint8_t* data, size_t len);
std::string base64_decode(const std::string& b64);
std::string url_encode(const std::string& s);
std::string uuid_v4();
std::string offline_uuid(const std::string& username);
std::string iso8601_now();
std::string random_username();

// Paths & OS Integration
fs::path current_executable_path();
fs::path user_data_dir();
std::string current_os_name();
std::string detect_lan_ip();
bool is_tcp_port_available(uint16_t port);
void open_path(const fs::path& path);
void open_url(const std::string& url);

// Native File Dialogs
std::vector<fs::path> pick_files_dialog(
    const std::string& title,
    const std::string& filter_label,
    const std::vector<std::string>& extensions,
    bool multi
);

// Clipboard (Text & Image)
bool copy_text_to_clipboard(const std::string& text);
bool copy_png_to_clipboard(const fs::path& png_path);

// ZIP Extraction & Inspection (miniz)
bool extract_zip(
    const fs::path& zip_path,
    const fs::path& dest_dir,
    const std::vector<std::string>& exclude_prefixes,
    std::string& error_out
);
std::optional<std::string> read_zip_entry_text(const fs::path& zip_path, const std::string& entry_name);

// Process Management
struct ProcessCaptureResult {
    int exit_code = -1;
    std::string stdout_str;
    std::string stderr_str;
};

ProcessCaptureResult run_process_capture(
    const std::string& exe,
    const std::vector<std::string>& args,
    const fs::path& cwd = {}
);

class ManagedProcess {
public:
    ManagedProcess();
    ~ManagedProcess();
    ManagedProcess(const ManagedProcess&) = delete;
    ManagedProcess& operator=(const ManagedProcess&) = delete;

    bool start(
        const std::string& exe,
        const std::vector<std::string>& args,
        const fs::path& cwd,
        std::function<void(const std::string& stream, const std::string& line)> on_line,
        std::function<void(int exit_code)> on_exit,
        std::string& error_out,
        bool kill_with_parent = false
    );

    bool write_stdin(const std::string& text);
    void kill();
    bool is_running() const { return running_.load(); }
    uint32_t pid() const { return pid_.load(); }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::atomic<bool> running_{false};
    std::atomic<uint32_t> pid_{0};
};

} // namespace tarn::plat
