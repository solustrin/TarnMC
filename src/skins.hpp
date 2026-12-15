#pragma once

#include "models.hpp"
#include "storage.hpp"

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace tarn::skins {

struct PngInfo {
    uint32_t width = 0;
    uint32_t height = 0;
};

struct FetchedSkin {
    std::string username;
    std::string model = "classic"; // classic | slim
    std::string url;
    std::vector<uint8_t> png_bytes;
};

/// Validates PNG header and reads image dimensions. Throws std::runtime_error if invalid.
PngInfo validate_skin_png(const std::vector<uint8_t>& bytes, bool strict_mojang_dims = false);

/// Fetches a Minecraft player's skin PNG and arm model from Mojang's public API by username.
FetchedSkin fetch_skin_by_username(const std::string& username);

/// Pulls the current live skin for an account (Microsoft / Authlib / Ely.by / Offline)
/// and caches it in `paths.skins_dir`. Updates `account.skin_file`, `skin_model`, `skin_url`.
/// Returns data URI of the skin (or empty string if default / no custom skin).
std::string refresh_account_skin(
    const LauncherPaths& paths,
    Account& account,
    const std::optional<std::string>& msa_client_id
);

/// Applies raw PNG skin bytes + model ("classic"|"slim") to an account:
/// - offline: saves locally for LocalSkinServer injection
/// - microsoft: uploads via Minecraft Services API + caches locally
/// - authlib: uploads via Yggdrasil texture API + caches locally
/// - elyby: throws with guidance to update via Ely.by web cabinet
/// Returns data URI of the applied skin.
std::string apply_account_skin(
    const LauncherPaths& paths,
    Account& account,
    const std::vector<uint8_t>& png_bytes,
    const std::string& model,
    const std::optional<std::string>& msa_client_id
);

/// Resets an account's skin to default (and clears local cached PNG).
void reset_account_skin(
    const LauncherPaths& paths,
    Account& account,
    const std::optional<std::string>& msa_client_id
);

/// Lightweight localhost Yggdrasil HTTP server used by authlib-injector to inject
/// custom skins for offline/local accounts in-game with valid SHA1withRSA signatures.
class LocalSkinServer {
public:
    LocalSkinServer();
    ~LocalSkinServer();
    LocalSkinServer(const LocalSkinServer&) = delete;
    LocalSkinServer& operator=(const LocalSkinServer&) = delete;

    /// Starts the server if not already running and returns the base API URL (e.g. http://127.0.0.1:54321).
    std::string ensure_started();

    /// Stops the background server thread cleanly.
    void stop();

    /// Updates served offline/local skin profiles from the current accounts list.
    void sync_accounts(const LauncherPaths& paths, const std::vector<Account>& accounts);

    /// Returns Base64-encoded Yggdrasil metadata JSON for `-Dauthlibinjector.yggdrasil.prefetched=...`.
    std::string prefetched_metadata_base64() const;

    struct SignedTexture {
        std::string value_b64;
        std::string signature_b64;
    };

    /// Builds & signs the `textures` property payload for an offline account (requires ensure_started + sync_accounts).
    std::optional<SignedTexture> signed_texture_for_account(const Account& acc) const;

private:
    struct ProfileEntry {
        std::string uuid_nodash;
        std::string username;
        std::string model; // classic | slim
        std::string skin_hash;
    };

    struct CryptoImpl;

    void server_loop();
    void handle_client(intptr_t client_sock);
    std::string build_metadata_json() const;

    std::unique_ptr<CryptoImpl> crypto_;
    std::string public_key_pem_;

    mutable std::mutex mu_;
    std::map<std::string, ProfileEntry> by_uuid_;
    std::map<std::string, ProfileEntry> by_name_lower_;
    std::map<std::string, std::vector<uint8_t>> textures_by_hash_;

    std::atomic<bool> running_{false};
    intptr_t listen_sock_{-1};
    uint16_t port_{0};
    std::thread worker_;
};

} // namespace tarn::skins
