use crate::models::ModLoader;
use crate::storage::LauncherPaths;
use reqwest::Client;
use serde::{Deserialize, Serialize};
use serde_json::Value;
use std::fs;
use std::path::PathBuf;
use tokio::process::Command;

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct LoaderVersionOption {
    pub version: String,
    pub stable: bool,
}

pub async fn fetch_loader_versions(
    client: &Client,
    loader: &ModLoader,
    mc_version: &str,
) -> Result<Vec<LoaderVersionOption>, String> {
    match loader {
        ModLoader::Vanilla => Ok(Vec::new()),
        ModLoader::Fabric => fetch_fabric_versions(client, mc_version).await,
        ModLoader::Quilt => fetch_quilt_versions(client, mc_version).await,
        ModLoader::NeoForge => fetch_neoforge_versions(client, mc_version).await,
        ModLoader::Forge => fetch_forge_versions(client, mc_version).await,
    }
}

async fn fetch_fabric_versions(
    client: &Client,
    mc_version: &str,
) -> Result<Vec<LoaderVersionOption>, String> {
    let url = format!(
        "https://meta.fabricmc.net/v2/versions/loader/{}",
        urlencoding::encode(mc_version)
    );
    let data: Value = client
        .get(&url)
        .send()
        .await
        .map_err(|e| format!("Fabric Meta request failed: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid Fabric Meta JSON: {}", e))?;

    let mut out = Vec::new();
    if let Some(arr) = data.as_array() {
        for item in arr.iter().take(25) {
            if let Some(loader) = item.get("loader") {
                if let Some(ver) = loader.get("version").and_then(|v| v.as_str()) {
                    let stable = loader.get("stable").and_then(|v| v.as_bool()).unwrap_or(false);
                    out.push(LoaderVersionOption {
                        version: ver.to_string(),
                        stable,
                    });
                }
            }
        }
    }
    Ok(out)
}

async fn fetch_quilt_versions(
    client: &Client,
    mc_version: &str,
) -> Result<Vec<LoaderVersionOption>, String> {
    let url = format!(
        "https://meta.quiltmc.org/v3/versions/loader/{}",
        urlencoding::encode(mc_version)
    );
    let data: Value = client
        .get(&url)
        .send()
        .await
        .map_err(|e| format!("Quilt Meta request failed: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid Quilt Meta JSON: {}", e))?;

    let mut out = Vec::new();
    if let Some(arr) = data.as_array() {
        for item in arr.iter().take(25) {
            if let Some(loader) = item.get("loader") {
                if let Some(ver) = loader.get("version").and_then(|v| v.as_str()) {
                    let stable = !ver.contains("beta") && !ver.contains("alpha");
                    out.push(LoaderVersionOption {
                        version: ver.to_string(),
                        stable,
                    });
                }
            }
        }
    }
    Ok(out)
}

async fn fetch_neoforge_versions(
    client: &Client,
    mc_version: &str,
) -> Result<Vec<LoaderVersionOption>, String> {
    let url = "https://maven.neoforged.net/api/maven/versions/releases/net/neoforged/neoforge";
    let data: Value = client
        .get(url)
        .send()
        .await
        .map_err(|e| format!("NeoForge API request failed: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid NeoForge JSON: {}", e))?;

    let prefix = if let Some(rest) = mc_version.strip_prefix("1.") {
        if rest.contains('.') {
            format!("{}.", rest)
        } else {
            format!("{}.0.", rest)
        }
    } else {
        format!("{}.", mc_version)
    };

    let mut out = Vec::new();
    if let Some(arr) = data.get("versions").and_then(|v| v.as_array()) {
        for v in arr.iter().rev() {
            if let Some(s) = v.as_str() {
                if s.starts_with(&prefix) {
                    let stable = !s.contains("beta") && !s.contains("alpha");
                    out.push(LoaderVersionOption {
                        version: s.to_string(),
                        stable,
                    });
                    if out.len() >= 25 {
                        break;
                    }
                }
            }
        }
    }
    Ok(out)
}

async fn fetch_forge_versions(
    client: &Client,
    mc_version: &str,
) -> Result<Vec<LoaderVersionOption>, String> {
    let url = "https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json";
    let data: Value = client
        .get(url)
        .send()
        .await
        .map_err(|e| format!("Forge promotions request failed: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid Forge JSON: {}", e))?;

    let mut out = Vec::new();
    if let Some(promos) = data.get("promos").and_then(|v| v.as_object()) {
        let rec_key = format!("{}-recommended", mc_version);
        let lat_key = format!("{}-latest", mc_version);

        if let Some(v) = promos.get(&rec_key).and_then(|v| v.as_str()) {
            out.push(LoaderVersionOption {
                version: v.to_string(),
                stable: true,
            });
        }
        if let Some(v) = promos.get(&lat_key).and_then(|v| v.as_str()) {
            if !out.iter().any(|x| x.version == v) {
                out.push(LoaderVersionOption {
                    version: v.to_string(),
                    stable: false,
                });
            }
        }
    }
    Ok(out)
}

pub async fn resolve_loader_profile(
    client: &Client,
    paths: &LauncherPaths,
    java_path: &str,
    loader: &ModLoader,
    mc_version: &str,
    loader_version: Option<&str>,
) -> Result<Option<Value>, String> {
    match loader {
        ModLoader::Vanilla => Ok(None),
        ModLoader::Fabric => {
            let lver = match loader_version {
                Some(v) if !v.is_empty() => v.to_string(),
                _ => fetch_fabric_versions(client, mc_version)
                    .await?
                    .into_iter()
                    .next()
                    .map(|x| x.version)
                    .ok_or_else(|| format!("No Fabric loader found for Minecraft {}", mc_version))?,
            };
            let profile_id = format!("fabric-loader-{}-{}", lver, mc_version);
            let cache_path = paths
                .versions_dir
                .join(&profile_id)
                .join(format!("{}.json", profile_id));
            if cache_path.exists() {
                let text = fs::read_to_string(&cache_path)
                    .map_err(|e| format!("Failed reading cached Fabric profile: {}", e))?;
                return Ok(Some(
                    serde_json::from_str(&text)
                        .map_err(|e| format!("Invalid cached Fabric profile: {}", e))?,
                ));
            }
            let url = format!(
                "https://meta.fabricmc.net/v2/versions/loader/{}/{}/profile/json",
                urlencoding::encode(mc_version),
                urlencoding::encode(&lver)
            );
            let json: Value = client
                .get(&url)
                .send()
                .await
                .map_err(|e| format!("Failed downloading Fabric profile: {}", e))?
                .json()
                .await
                .map_err(|e| format!("Invalid Fabric profile JSON: {}", e))?;

            if let Some(parent) = cache_path.parent() {
                fs::create_dir_all(parent).ok();
            }
            fs::write(&cache_path, serde_json::to_string_pretty(&json).unwrap_or_default()).ok();
            Ok(Some(json))
        }
        ModLoader::Quilt => {
            let lver = match loader_version {
                Some(v) if !v.is_empty() => v.to_string(),
                _ => fetch_quilt_versions(client, mc_version)
                    .await?
                    .into_iter()
                    .next()
                    .map(|x| x.version)
                    .ok_or_else(|| format!("No Quilt loader found for Minecraft {}", mc_version))?,
            };
            let profile_id = format!("quilt-loader-{}-{}", lver, mc_version);
            let cache_path = paths
                .versions_dir
                .join(&profile_id)
                .join(format!("{}.json", profile_id));
            if cache_path.exists() {
                let text = fs::read_to_string(&cache_path)
                    .map_err(|e| format!("Failed reading cached Quilt profile: {}", e))?;
                return Ok(Some(
                    serde_json::from_str(&text)
                        .map_err(|e| format!("Invalid cached Quilt profile: {}", e))?,
                ));
            }
            let url = format!(
                "https://meta.quiltmc.org/v3/versions/loader/{}/{}/profile/json",
                urlencoding::encode(mc_version),
                urlencoding::encode(&lver)
            );
            let json: Value = client
                .get(&url)
                .send()
                .await
                .map_err(|e| format!("Failed downloading Quilt profile: {}", e))?
                .json()
                .await
                .map_err(|e| format!("Invalid Quilt profile JSON: {}", e))?;

            if let Some(parent) = cache_path.parent() {
                fs::create_dir_all(parent).ok();
            }
            fs::write(&cache_path, serde_json::to_string_pretty(&json).unwrap_or_default()).ok();
            Ok(Some(json))
        }
        ModLoader::NeoForge => {
            let lver = match loader_version {
                Some(v) if !v.is_empty() => v.to_string(),
                _ => fetch_neoforge_versions(client, mc_version)
                    .await?
                    .into_iter()
                    .next()
                    .map(|x| x.version)
                    .ok_or_else(|| format!("No NeoForge version found for Minecraft {}", mc_version))?,
            };
            let profile_id = format!("neoforge-{}", lver);
            let profile_path = paths
                .versions_dir
                .join(&profile_id)
                .join(format!("{}.json", profile_id));
            if !profile_path.exists() {
                let installer_url = format!(
                    "https://maven.neoforged.net/releases/net/neoforged/neoforge/{}/neoforge-{}-installer.jar",
                    lver, lver
                );
                run_forge_like_installer(client, paths, java_path, &installer_url, &profile_id).await?;
            }
            let text = fs::read_to_string(&profile_path).map_err(|e| {
                format!("NeoForge profile {} not found after install: {}", profile_id, e)
            })?;
            Ok(Some(
                serde_json::from_str(&text)
                    .map_err(|e| format!("Invalid NeoForge profile JSON: {}", e))?,
            ))
        }
        ModLoader::Forge => {
            let lver = match loader_version {
                Some(v) if !v.is_empty() => v.to_string(),
                _ => fetch_forge_versions(client, mc_version)
                    .await?
                    .into_iter()
                    .next()
                    .map(|x| x.version)
                    .ok_or_else(|| format!("No Forge version found for Minecraft {}", mc_version))?,
            };
            let full_ver = format!("{}-{}", mc_version, lver);
            let profile_id = format!("{}-forge-{}", mc_version, lver);
            let profile_path = paths
                .versions_dir
                .join(&profile_id)
                .join(format!("{}.json", profile_id));
            if !profile_path.exists() {
                let installer_url = format!(
                    "https://maven.minecraftforge.net/net/minecraftforge/forge/{}/forge-{}-installer.jar",
                    full_ver, full_ver
                );
                run_forge_like_installer(client, paths, java_path, &installer_url, &profile_id).await?;
            }
            let text = fs::read_to_string(&profile_path).map_err(|e| {
                format!("Forge profile {} not found after install: {}", profile_id, e)
            })?;
            Ok(Some(
                serde_json::from_str(&text)
                    .map_err(|e| format!("Invalid Forge profile JSON: {}", e))?,
            ))
        }
    }
}

async fn run_forge_like_installer(
    client: &Client,
    paths: &LauncherPaths,
    java_path: &str,
    installer_url: &str,
    tag: &str,
) -> Result<(), String> {
    let installer_path: PathBuf = paths.meta_dir.join(format!("{}-installer.jar", tag));
    if !installer_path.exists() {
        let bytes = client
            .get(installer_url)
            .send()
            .await
            .map_err(|e| format!("Failed downloading installer {}: {}", installer_url, e))?
            .error_for_status()
            .map_err(|e| format!("Installer HTTP error {}: {}", installer_url, e))?
            .bytes()
            .await
            .map_err(|e| format!("Failed reading installer bytes: {}", e))?;
        fs::write(&installer_path, &bytes)
            .map_err(|e| format!("Failed writing installer JAR: {}", e))?;
    }

    let lp_path = paths.root.join("launcher_profiles.json");
    if !lp_path.exists() {
        fs::write(&lp_path, r#"{"profiles":{}}"#).ok();
    }

    let mut cmd = Command::new(java_path);
    cmd.arg("-jar")
        .arg(&installer_path)
        .arg("--installClient")
        .arg(&paths.root);
    #[cfg(target_os = "windows")]
    cmd.creation_flags(0x08000000);

    let out = cmd
        .output()
        .await
        .map_err(|e| format!("Failed running loader installer: {}", e))?;

    if !out.status.success() {
        let stderr = String::from_utf8_lossy(&out.stderr);
        let stdout = String::from_utf8_lossy(&out.stdout);
        return Err(format!(
            "Loader installer exited with {}: {}\n{}",
            out.status, stderr, stdout
        ));
    }

    Ok(())
}
