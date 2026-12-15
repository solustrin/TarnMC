use crate::models::{Account, AccountKind, MsaDeviceCodeResponse};
use crate::storage::LauncherPaths;
use md5::{Digest, Md5};
use reqwest::Client;
use serde_json::{json, Value};
use std::fs;
use std::path::PathBuf;
use uuid::Uuid;

pub fn create_offline_account(username: &str) -> Result<Account, String> {
    let trimmed = username.trim();
    if trimmed.is_empty() || trimmed.len() > 32 {
        return Err("Username must be between 1 and 32 characters".to_string());
    }
    let uuid = offline_player_uuid(trimmed);
    Ok(Account {
        id: Uuid::new_v4().to_string(),
        kind: AccountKind::Offline,
        username: trimmed.to_string(),
        uuid,
        access_token: None,
        refresh_token: None,
        auth_server_url: None,
        expires_at: None,
    })
}

pub fn offline_player_uuid(username: &str) -> String {
    let mut hasher = Md5::new();
    hasher.update(format!("OfflinePlayer:{}", username).as_bytes());
    let mut bytes: [u8; 16] = hasher.finalize().into();
    bytes[6] = (bytes[6] & 0x0f) | 0x30;
    bytes[8] = (bytes[8] & 0x3f) | 0x80;
    format!(
        "{:02x}{:02x}{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}",
        bytes[0], bytes[1], bytes[2], bytes[3],
        bytes[4], bytes[5],
        bytes[6], bytes[7],
        bytes[8], bytes[9],
        bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]
    )
}

pub async fn login_elyby(
    client: &Client,
    login: &str,
    password: &str,
) -> Result<Account, String> {
    login_yggdrasil(
        client,
        "https://authserver.ely.by/auth/authenticate",
        Some("https://authserver.ely.by/api/authlib-injector".to_string()),
        AccountKind::ElyBy,
        login,
        password,
    )
    .await
}

pub async fn login_custom_authlib(
    client: &Client,
    server_url: &str,
    login: &str,
    password: &str,
) -> Result<Account, String> {
    let base = server_url.trim().trim_end_matches('/');
    if !base.starts_with("http://") && !base.starts_with("https://") {
        return Err("Auth server URL must start with https:// or http://".to_string());
    }
    let endpoint = format!("{}/authserver/authenticate", base);
    login_yggdrasil(
        client,
        &endpoint,
        Some(base.to_string()),
        AccountKind::Authlib,
        login,
        password,
    )
    .await
}

async fn login_yggdrasil(
    client: &Client,
    endpoint: &str,
    auth_server_url: Option<String>,
    kind: AccountKind,
    login: &str,
    password: &str,
) -> Result<Account, String> {
    let payload = json!({
        "agent": { "name": "Minecraft", "version": 1 },
        "username": login.trim(),
        "password": password,
        "clientToken": Uuid::new_v4().to_string().replace('-', ""),
        "requestUser": false
    });

    let resp = client
        .post(endpoint)
        .json(&payload)
        .send()
        .await
        .map_err(|e| format!("Auth server connection failed: {}", e))?;

    let status = resp.status();
    let body: Value = resp
        .json()
        .await
        .map_err(|e| format!("Invalid response from auth server: {}", e))?;

    if !status.is_success() {
        let msg = body
            .get("errorMessage")
            .and_then(|v| v.as_str())
            .unwrap_or("Authentication failed (check credentials)");
        return Err(msg.to_string());
    }

    let access_token = body
        .get("accessToken")
        .and_then(|v| v.as_str())
        .ok_or_else(|| "Missing accessToken in auth response".to_string())?
        .to_string();

    let profile = body
        .get("selectedProfile")
        .ok_or_else(|| "No Minecraft profile attached to this account".to_string())?;
    let raw_uuid = profile
        .get("id")
        .and_then(|v| v.as_str())
        .ok_or_else(|| "Missing profile UUID".to_string())?;
    let username = profile
        .get("name")
        .and_then(|v| v.as_str())
        .ok_or_else(|| "Missing profile username".to_string())?
        .to_string();

    Ok(Account {
        id: Uuid::new_v4().to_string(),
        kind,
        username,
        uuid: format_dashed_uuid(raw_uuid),
        access_token: Some(access_token),
        refresh_token: None,
        auth_server_url,
        expires_at: None,
    })
}

pub async fn start_msa_device_code(
    client: &Client,
    client_id: &str,
) -> Result<MsaDeviceCodeResponse, String> {
    let cid = client_id.trim();
    if cid.is_empty() {
        return Err(
            "Microsoft login requires an Azure App Client ID. Set it in Settings or enter it above."
                .to_string(),
        );
    }

    let resp = client
        .post("https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode")
        .form(&[
            ("client_id", cid),
            ("scope", "XboxLive.signin offline_access"),
        ])
        .send()
        .await
        .map_err(|e| format!("Microsoft device code request failed: {}", e))?;

    let status = resp.status();
    let json: Value = resp
        .json()
        .await
        .map_err(|e| format!("Invalid Microsoft response: {}", e))?;

    if !status.is_success() {
        let msg = json
            .get("error_description")
            .and_then(|v| v.as_str())
            .unwrap_or("Failed to start Microsoft device code flow");
        return Err(msg.to_string());
    }

    Ok(MsaDeviceCodeResponse {
        user_code: json["user_code"].as_str().unwrap_or_default().to_string(),
        device_code: json["device_code"].as_str().unwrap_or_default().to_string(),
        verification_uri: json["verification_uri"]
            .as_str()
            .unwrap_or("https://microsoft.com/link")
            .to_string(),
        expires_in: json["expires_in"].as_u64().unwrap_or(900),
        interval: json["interval"].as_u64().unwrap_or(5),
        message: json["message"].as_str().unwrap_or_default().to_string(),
    })
}

pub async fn poll_msa_device_code(
    client: &Client,
    client_id: &str,
    device_code: &str,
) -> Result<Option<Account>, String> {
    let resp = client
        .post("https://login.microsoftonline.com/consumers/oauth2/v2.0/token")
        .form(&[
            ("grant_type", "urn:ietf:params:oauth:grant-type:device_code"),
            ("client_id", client_id.trim()),
            ("device_code", device_code),
        ])
        .send()
        .await
        .map_err(|e| format!("Microsoft token poll failed: {}", e))?;

    let body: Value = resp
        .json()
        .await
        .map_err(|e| format!("Invalid token response: {}", e))?;

    if let Some(err) = body.get("error").and_then(|v| v.as_str()) {
        if err == "authorization_pending" || err == "slow_down" {
            return Ok(None);
        }
        let desc = body
            .get("error_description")
            .and_then(|v| v.as_str())
            .unwrap_or(err);
        return Err(desc.to_string());
    }

    let ms_access = body["access_token"]
        .as_str()
        .ok_or_else(|| "Missing Microsoft access_token".to_string())?;
    let ms_refresh = body["refresh_token"].as_str().map(String::from);

    let xbl: Value = client
        .post("https://user.auth.xboxlive.com/user/authenticate")
        .json(&json!({
            "Properties": {
                "AuthMethod": "RPS",
                "SiteName": "user.auth.xboxlive.com",
                "RpsTicket": format!("d={}", ms_access)
            },
            "RelyingParty": "http://auth.xboxlive.com",
            "TokenType": "JWT"
        }))
        .send()
        .await
        .map_err(|e| format!("Xbox Live auth failed: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid Xbox Live JSON: {}", e))?;

    let xbl_token = xbl["Token"]
        .as_str()
        .ok_or_else(|| "Missing Xbox Live Token".to_string())?;
    let uhs = xbl
        .pointer("/DisplayClaims/xui/0/uhs")
        .and_then(|v| v.as_str())
        .ok_or_else(|| "Missing Xbox user hash".to_string())?;

    let xsts: Value = client
        .post("https://xsts.auth.xboxlive.com/xsts/authorize")
        .json(&json!({
            "Properties": {
                "SandboxId": "RETAIL",
                "UserTokens": [xbl_token]
            },
            "RelyingParty": "rp://api.minecraftservices.com/",
            "TokenType": "JWT"
        }))
        .send()
        .await
        .map_err(|e| format!("XSTS auth failed: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid XSTS JSON: {}", e))?;

    let xsts_token = xsts["Token"]
        .as_str()
        .ok_or_else(|| "XSTS authorization rejected (check Xbox profile)".to_string())?;

    let mc_auth: Value = client
        .post("https://api.minecraftservices.com/authentication/login_with_xbox")
        .json(&json!({
            "identityToken": format!("XBL3.0 x={};{}", uhs, xsts_token)
        }))
        .send()
        .await
        .map_err(|e| format!("Minecraft auth failed: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid Minecraft auth JSON: {}", e))?;

    let mc_token = mc_auth["access_token"]
        .as_str()
        .ok_or_else(|| "Missing Minecraft access token".to_string())?
        .to_string();

    let profile: Value = client
        .get("https://api.minecraftservices.com/minecraft/profile")
        .bearer_auth(&mc_token)
        .send()
        .await
        .map_err(|e| format!("Failed fetching Minecraft profile: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid Minecraft profile JSON: {}", e))?;

    let raw_uuid = profile["id"]
        .as_str()
        .ok_or_else(|| "This Microsoft account does not own Minecraft Java Edition".to_string())?;
    let username = profile["name"]
        .as_str()
        .ok_or_else(|| "Missing Minecraft username".to_string())?
        .to_string();

    Ok(Some(Account {
        id: Uuid::new_v4().to_string(),
        kind: AccountKind::Microsoft,
        username,
        uuid: format_dashed_uuid(raw_uuid),
        access_token: Some(mc_token),
        refresh_token: ms_refresh,
        auth_server_url: None,
        expires_at: Some(chrono::Utc::now().timestamp() + 86000),
    }))
}

pub async fn ensure_authlib_injector(
    client: &Client,
    paths: &LauncherPaths,
) -> Result<PathBuf, String> {
    let jar_path = paths.authlib_dir.join("authlib-injector.jar");
    if jar_path.exists() {
        return Ok(jar_path);
    }

    let meta: Value = client
        .get("https://authlib-injector.yushi.moe/artifact/latest.json")
        .send()
        .await
        .map_err(|e| format!("Failed fetching authlib-injector metadata: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid authlib-injector metadata: {}", e))?;

    let url = meta["download_url"]
        .as_str()
        .ok_or_else(|| "Missing authlib-injector download_url".to_string())?;

    let bytes = client
        .get(url)
        .send()
        .await
        .map_err(|e| format!("Failed downloading authlib-injector: {}", e))?
        .error_for_status()
        .map_err(|e| format!("authlib-injector HTTP error: {}", e))?
        .bytes()
        .await
        .map_err(|e| format!("Failed reading authlib-injector bytes: {}", e))?;

    fs::write(&jar_path, &bytes)
        .map_err(|e| format!("Failed saving authlib-injector.jar: {}", e))?;
    Ok(jar_path)
}

fn format_dashed_uuid(raw: &str) -> String {
    let clean: String = raw.chars().filter(|c| *c != '-').collect();
    if clean.len() == 32 {
        format!(
            "{}-{}-{}-{}-{}",
            &clean[0..8],
            &clean[8..12],
            &clean[12..16],
            &clean[16..20],
            &clean[20..32]
        )
    } else {
        raw.to_string()
    }
}
