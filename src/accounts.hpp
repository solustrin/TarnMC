#pragma once

#include "models.hpp"
#include "storage.hpp"
#include <optional>
#include <string>

namespace tarn::accounts {

Account create_offline(const std::string& username);
Account login_elyby(const std::string& login, const std::string& password);
Account login_authlib(const std::string& server_url, const std::string& login, const std::string& password);

json start_msa_device_code(const std::string& client_id);
std::optional<Account> poll_msa_device_code(const std::string& client_id, const std::string& device_code);

fs::path ensure_authlib_injector(const LauncherPaths& paths);

} // namespace tarn::accounts
