use crate::models::{InstalledMod, Instance, ModLoader, SharedMod};
use crate::storage::{link_or_copy, LauncherPaths};
use chrono::Utc;
use futures_util::stream::{self, StreamExt};
use reqwest::Client;
use serde::{Deserialize, Serialize};
use serde_json::Value;
use std::collections::{HashSet, VecDeque};
use std::fs;
use std::io::Read;
use std::path::{Path, PathBuf};
use uuid::Uuid;

const MODRINTH_API: &str = "https://api.modrinth.com/v2";

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ModrinthHit {
    pub project_id: String,
    pub slug: String,
    pub title: String,
    pub description: String,
    pub author: String,
    pub icon_url: Option<String>,
    pub downloads: u64,
    pub project_type: String,
    pub categories: Vec<String>,
    pub versions: Vec<String>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ModrinthSearchPage {
    pub hits: Vec<ModrinthHit>,
    pub total_hits: u64,
    pub offset: u32,
    pub limit: u32,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ModrinthDependency {
    pub version_id: Option<String>,
    pub project_id: Option<String>,
    pub dependency_type: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ModrinthVersionItem {
    pub id: String,
    pub project_id: String,
    pub name: String,
    pub version_number: String,
    pub game_versions: Vec<String>,
    pub loaders: Vec<String>,
    pub filename: String,
    pub download_url: String,
    pub size: u64,
    pub dependencies: Vec<ModrinthDependency>,
}

pub async fn search_modrinth(
    client: &Client,
    query: &str,
    project_type: &str,
    mc_version: Option<&str>,
    loader: Option<&str>,
    index: &str,
    offset: u32,
    limit: u32,
) -> Result<ModrinthSearchPage, String> {
    let mut facets: Vec<String> = vec![format!("[\"project_type:{}\"]", project_type)];
    if let Some(v) = mc_version.filter(|s| !s.trim().is_empty()) {
        facets.push(format!("[\"versions:{}\"]", v.trim()));
    }
    if let Some(l) = loader.filter(|s| !s.trim().is_empty() && *s != "vanilla") {
        facets.push(format!("[\"categories:{}\"]", l.trim().to_lowercase()));
    }
    let facets_param = format!("[{}]", facets.join(","));
    let safe_index = match index {
        "downloads" | "follows" | "newest" | "updated" => index,
        _ => "relevance",
    };
    let clamped_limit = limit.clamp(1, 50);

    let url = format!(
        "{}/search?query={}&facets={}&index={}&offset={}&limit={}",
        MODRINTH_API,
        urlencoding::encode(query),
        urlencoding::encode(&facets_param),
        safe_index,
        offset,
        clamped_limit
    );

    let data: Value = client
        .get(&url)
        .header("User-Agent", "TarnLauncher/1.1.0")
        .send()
        .await
        .map_err(|e| format!("Modrinth search failed: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid Modrinth JSON: {}", e))?;

    let total_hits = data["total_hits"].as_u64().unwrap_or(0);
    let mut hits = Vec::new();
    if let Some(arr) = data.get("hits").and_then(|h| h.as_array()) {
        for h in arr {
            hits.push(ModrinthHit {
                project_id: h["project_id"].as_str().unwrap_or_default().to_string(),
                slug: h["slug"].as_str().unwrap_or_default().to_string(),
                title: h["title"].as_str().unwrap_or_default().to_string(),
                description: h["description"].as_str().unwrap_or_default().to_string(),
                author: h["author"].as_str().unwrap_or("Unknown").to_string(),
                icon_url: h["icon_url"].as_str().map(String::from),
                downloads: h["downloads"].as_u64().unwrap_or(0),
                project_type: h["project_type"].as_str().unwrap_or(project_type).to_string(),
                categories: h["categories"]
                    .as_array()
                    .map(|a| a.iter().filter_map(|v| v.as_str().map(String::from)).collect())
                    .unwrap_or_default(),
                versions: h["versions"]
                    .as_array()
                    .map(|a| a.iter().filter_map(|v| v.as_str().map(String::from)).collect())
                    .unwrap_or_default(),
            });
        }
    }

    Ok(ModrinthSearchPage {
        hits,
        total_hits,
        offset,
        limit: clamped_limit,
    })
}

fn parse_version_value(v: &Value) -> Option<ModrinthVersionItem> {
    let file = v
        .get("files")
        .and_then(|f| f.as_array())
        .and_then(|files| {
            files
                .iter()
                .find(|f| f["primary"].as_bool() == Some(true))
                .or_else(|| files.first())
        })?;
    let dl_url = file["url"].as_str()?;
    let filename = file["filename"].as_str()?;

    let dependencies = v
        .get("dependencies")
        .and_then(|d| d.as_array())
        .map(|arr| {
            arr.iter()
                .map(|dep| ModrinthDependency {
                    version_id: dep["version_id"].as_str().map(String::from),
                    project_id: dep["project_id"].as_str().map(String::from),
                    dependency_type: dep["dependency_type"]
                        .as_str()
                        .unwrap_or("optional")
                        .to_string(),
                })
                .collect()
        })
        .unwrap_or_default();

    Some(ModrinthVersionItem {
        id: v["id"].as_str().unwrap_or_default().to_string(),
        project_id: v["project_id"].as_str().unwrap_or_default().to_string(),
        name: v["name"].as_str().unwrap_or(filename).to_string(),
        version_number: v["version_number"].as_str().unwrap_or_default().to_string(),
        game_versions: v["game_versions"]
            .as_array()
            .map(|a| a.iter().filter_map(|x| x.as_str().map(String::from)).collect())
            .unwrap_or_default(),
        loaders: v["loaders"]
            .as_array()
            .map(|a| a.iter().filter_map(|x| x.as_str().map(String::from)).collect())
            .unwrap_or_default(),
        filename: filename.to_string(),
        download_url: dl_url.to_string(),
        size: file["size"].as_u64().unwrap_or(0),
        dependencies,
    })
}

pub async fn get_project_versions(
    client: &Client,
    project_id: &str,
    mc_version: Option<&str>,
    loader: Option<&str>,
) -> Result<Vec<ModrinthVersionItem>, String> {
    let mut query_parts = Vec::new();
    if let Some(v) = mc_version.filter(|s| !s.trim().is_empty()) {
        query_parts.push(format!(
            "game_versions={}",
            urlencoding::encode(&format!("[\"{}\"]", v.trim()))
        ));
    }
    if let Some(l) = loader.filter(|s| !s.trim().is_empty() && *s != "vanilla") {
        query_parts.push(format!(
            "loaders={}",
            urlencoding::encode(&format!("[\"{}\"]", l.trim().to_lowercase()))
        ));
    }
    let qs = if query_parts.is_empty() {
        String::new()
    } else {
        format!("?{}", query_parts.join("&"))
    };

    let url = format!("{}/project/{}/version{}", MODRINTH_API, project_id, qs);
    let data: Value = client
        .get(&url)
        .header("User-Agent", "TarnLauncher/1.1.0")
        .send()
        .await
        .map_err(|e| format!("Modrinth versions request failed: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid Modrinth versions JSON: {}", e))?;

    let mut out = Vec::new();
    if let Some(arr) = data.as_array() {
        for v in arr.iter().take(20) {
            if let Some(item) = parse_version_value(v) {
                out.push(item);
            }
        }
    }
    Ok(out)
}

async fn get_version_by_id(client: &Client, version_id: &str) -> Result<ModrinthVersionItem, String> {
    let url = format!("{}/version/{}", MODRINTH_API, version_id);
    let data: Value = client
        .get(&url)
        .header("User-Agent", "TarnLauncher/1.1.0")
        .send()
        .await
        .map_err(|e| format!("Modrinth version lookup failed: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid Modrinth version JSON: {}", e))?;
    parse_version_value(&data).ok_or_else(|| "Version has no downloadable file".to_string())
}

async fn get_project_title(client: &Client, project_id: &str) -> Option<String> {
    let url = format!("{}/project/{}", MODRINTH_API, project_id);
    let data: Value = client
        .get(&url)
        .header("User-Agent", "TarnLauncher/1.1.0")
        .send()
        .await
        .ok()?
        .json()
        .await
        .ok()?;
    data["title"].as_str().map(String::from)
}

/// Downloads a Modrinth mod + ALL required dependencies (like Fabric API, Cloth Config, YACL, etc.)
/// into the shared `tarn_data/mod_library/` (skipping re-downloads if already cached!)
/// and optionally hard-links them directly into an instance's `mods/` folder.
pub async fn download_mod_with_dependencies(
    client: &Client,
    paths: &LauncherPaths,
    project_id: &str,
    project_title: &str,
    mc_version: Option<&str>,
    loader: Option<&str>,
    apply_instance_id: Option<&str>,
) -> Result<(Vec<SharedMod>, Vec<String>), String> {
    let versions = get_project_versions(client, project_id, mc_version, loader).await?;
    let root_ver = versions.into_iter().next().ok_or_else(|| {
        format!(
            "No compatible build of {} found for {} {}",
            project_title,
            mc_version.unwrap_or("this version"),
            loader.unwrap_or("")
        )
    })?;

    let mut queue: VecDeque<(ModrinthVersionItem, Option<String>, bool)> = VecDeque::new();
    let mut visited_projects: HashSet<String> = HashSet::new();
    visited_projects.insert(root_ver.project_id.clone());
    queue.push_back((root_ver, Some(project_title.to_string()), false));

    let mut saved_entries: Vec<SharedMod> = Vec::new();
    let mut dep_names: Vec<String> = Vec::new();
    let mut processed = 0usize;

    while let Some((ver, known_title, is_dep)) = queue.pop_front() {
        processed += 1;
        if processed > 24 {
            break;
        }

        let safe_name = sanitize_filename(&ver.filename)?;
        let shared_path = paths.mod_library_dir.join(&safe_name);

        // Reuse existing file in shared library — never download twice!
        let size_bytes = if shared_path.exists() {
            fs::metadata(&shared_path).map(|m| m.len()).unwrap_or(ver.size)
        } else {
            let bytes = client
                .get(&ver.download_url)
                .header("User-Agent", "TarnLauncher/1.1.0")
                .send()
                .await
                .map_err(|e| format!("Failed downloading {}: {}", safe_name, e))?
                .error_for_status()
                .map_err(|e| format!("HTTP error downloading {}: {}", safe_name, e))?
                .bytes()
                .await
                .map_err(|e| format!("Failed reading bytes: {}", e))?;
            fs::write(&shared_path, &bytes)
                .map_err(|e| format!("Failed saving {}: {}", shared_path.display(), e))?;
            bytes.len() as u64
        };

        // Optionally apply straight into the target instance via hard link
        if let Some(iid) = apply_instance_id {
            let mc_dir = paths.ensure_instance_dirs(iid)?;
            let inst_dst = mc_dir.join("mods").join(&safe_name);
            link_or_copy(&shared_path, &inst_dst)?;
        }

        let title = match known_title {
            Some(t) => t,
            None => get_project_title(client, &ver.project_id)
                .await
                .unwrap_or_else(|| ver.name.clone()),
        };

        if is_dep {
            dep_names.push(title.clone());
        }

        saved_entries.push(SharedMod {
            id: Uuid::new_v4().to_string(),
            filename: safe_name,
            title,
            project_id: Some(ver.project_id.clone()),
            version_number: Some(ver.version_number.clone()),
            mc_versions: ver.game_versions.clone(),
            loaders: ver.loaders.clone(),
            source: "modrinth".to_string(),
            size_bytes,
            added_at: Utc::now().to_rfc3339(),
        });

        // Queue required dependencies recursively!
        for dep in &ver.dependencies {
            if dep.dependency_type != "required" {
                continue;
            }
            if let Some(ref pid) = dep.project_id {
                if visited_projects.contains(pid) {
                    continue;
                }
            }
            let dep_ver = if let Some(ref vid) = dep.version_id {
                get_version_by_id(client, vid).await.ok()
            } else if let Some(ref pid) = dep.project_id {
                get_project_versions(client, pid, mc_version, loader)
                    .await
                    .ok()
                    .and_then(|v| v.into_iter().next())
            } else {
                None
            };

            if let Some(dv) = dep_ver {
                if visited_projects.insert(dv.project_id.clone()) {
                    queue.push_back((dv, None, true));
                }
            }
        }
    }

    Ok((saved_entries, dep_names))
}

pub async fn install_modrinth_asset_file(
    client: &Client,
    paths: &LauncherPaths,
    instance_id: &str,
    project_type: &str,
    download_url: &str,
    filename: &str,
) -> Result<String, String> {
    let mc_dir = paths.ensure_instance_dirs(instance_id)?;
    let subdir = match project_type {
        "resourcepack" => "resourcepacks",
        "shader" => "shaderpacks",
        _ => "mods",
    };
    let safe_name = sanitize_filename(filename)?;
    let dest = mc_dir.join(subdir).join(&safe_name);

    let bytes = client
        .get(download_url)
        .header("User-Agent", "TarnLauncher/1.1.0")
        .send()
        .await
        .map_err(|e| format!("Failed downloading {}: {}", safe_name, e))?
        .error_for_status()
        .map_err(|e| format!("HTTP error downloading {}: {}", safe_name, e))?
        .bytes()
        .await
        .map_err(|e| format!("Failed reading bytes: {}", e))?;

    fs::write(&dest, &bytes).map_err(|e| format!("Failed saving {}: {}", dest.display(), e))?;
    Ok(safe_name)
}

/// Imports one or more local `.jar` files into `tarn_data/mod_library/`, parsing mod metadata inside each jar,
/// and optionally applies them straight to a target instance.
pub fn import_local_mod_jars(
    paths: &LauncherPaths,
    apply_instance_id: Option<&str>,
) -> Result<Vec<SharedMod>, String> {
    let picked = rfd::FileDialog::new()
        .set_title("Import Local Minecraft Mods (.jar)")
        .add_filter("Minecraft Mods", &["jar"])
        .pick_files();

    let Some(files) = picked else {
        return Ok(Vec::new());
    };

    let mut imported = Vec::new();
    for src in files {
        let Some(raw_name) = src.file_name().and_then(|s| s.to_str()) else {
            continue;
        };
        let safe_name = sanitize_filename(raw_name)?;
        let shared_dst = paths.mod_library_dir.join(&safe_name);
        fs::copy(&src, &shared_dst)
            .map_err(|e| format!("Failed importing {}: {}", safe_name, e))?;

        let size_bytes = fs::metadata(&shared_dst).map(|m| m.len()).unwrap_or(0);
        let (title, version_number, loaders) = inspect_jar_metadata(&shared_dst, &safe_name);

        if let Some(iid) = apply_instance_id {
            let mc_dir = paths.ensure_instance_dirs(iid)?;
            let inst_dst = mc_dir.join("mods").join(&safe_name);
            link_or_copy(&shared_dst, &inst_dst)?;
        }

        imported.push(SharedMod {
            id: Uuid::new_v4().to_string(),
            filename: safe_name,
            title,
            project_id: None,
            version_number,
            mc_versions: Vec::new(),
            loaders,
            source: "local".to_string(),
            size_bytes,
            added_at: Utc::now().to_rfc3339(),
        });
    }

    Ok(imported)
}

fn inspect_jar_metadata(jar_path: &Path, fallback_name: &str) -> (String, Option<String>, Vec<String>) {
    let default_title = fallback_name.trim_end_matches(".jar").to_string();
    let Ok(f) = fs::File::open(jar_path) else {
        return (default_title, None, Vec::new());
    };
    let Ok(mut zip) = zip::ZipArchive::new(f) else {
        return (default_title, None, Vec::new());
    };

    // Check Fabric metadata
    if let Ok(mut entry) = zip.by_name("fabric.mod.json") {
        let mut s = String::new();
        if entry.read_to_string(&mut s).is_ok() {
            if let Ok(json) = serde_json::from_str::<Value>(&s) {
                let title = json["name"]
                    .as_str()
                    .or_else(|| json["id"].as_str())
                    .unwrap_or(&default_title)
                    .to_string();
                let ver = json["version"].as_str().map(String::from);
                return (title, ver, vec!["fabric".to_string()]);
            }
        }
    }

    // Check Quilt metadata
    if let Ok(mut entry) = zip.by_name("quilt.mod.json") {
        let mut s = String::new();
        if entry.read_to_string(&mut s).is_ok() {
            if let Ok(json) = serde_json::from_str::<Value>(&s) {
                let title = json
                    .pointer("/quilt_loader/metadata/name")
                    .and_then(|v| v.as_str())
                    .unwrap_or(&default_title)
                    .to_string();
                let ver = json
                    .pointer("/quilt_loader/version")
                    .and_then(|v| v.as_str())
                    .map(String::from);
                return (title, ver, vec!["quilt".to_string()]);
            }
        }
    }

    // Check NeoForge / Forge mods.toml
    for (toml_path, loader_name) in [
        ("META-INF/neoforge.mods.toml", "neoforge"),
        ("META-INF/mods.toml", "forge"),
    ] {
        if let Ok(mut entry) = zip.by_name(toml_path) {
            let mut s = String::new();
            if entry.read_to_string(&mut s).is_ok() {
                let title = extract_toml_field(&s, "displayName").unwrap_or(default_title);
                let ver = extract_toml_field(&s, "version");
                return (title, ver, vec![loader_name.to_string()]);
            }
        }
    }

    (default_title, None, Vec::new())
}

fn extract_toml_field(content: &str, key: &str) -> Option<String> {
    for line in content.lines() {
        let t = line.trim();
        if let Some(rest) = t.strip_prefix(key) {
            let rest = rest.trim();
            if let Some(val) = rest.strip_prefix('=') {
                let cleaned = val.trim().trim_matches('"').trim_matches('\'');
                if !cleaned.is_empty() && !cleaned.contains("${") {
                    return Some(cleaned.to_string());
                }
            }
        }
    }
    None
}

pub fn apply_shared_mod(
    paths: &LauncherPaths,
    instance_id: &str,
    filename: &str,
) -> Result<(), String> {
    let safe_name = sanitize_filename(filename)?;
    let src = paths.mod_library_dir.join(&safe_name);
    if !src.exists() {
        return Err(format!("Shared mod {} not found in library", safe_name));
    }
    let mc_dir = paths.ensure_instance_dirs(instance_id)?;
    let dst = mc_dir.join("mods").join(&safe_name);
    let disabled_dst = mc_dir.join("mods").join(format!("{}.disabled", safe_name));
    if disabled_dst.exists() {
        let _ = fs::remove_file(&disabled_dst);
    }
    link_or_copy(&src, &dst)
}

pub fn remove_shared_mod_from_instance(
    paths: &LauncherPaths,
    instance_id: &str,
    filename: &str,
) -> Result<(), String> {
    let safe_name = sanitize_filename(filename)?;
    let mods_dir = paths.instance_mc_dir(instance_id).join("mods");
    let p1 = mods_dir.join(&safe_name);
    let p2 = mods_dir.join(format!("{}.disabled", safe_name));
    if p1.exists() {
        let _ = fs::remove_file(p1);
    }
    if p2.exists() {
        let _ = fs::remove_file(p2);
    }
    Ok(())
}

pub async fn install_modrinth_modpack(
    client: &Client,
    paths: &LauncherPaths,
    pack_title: &str,
    mrpack_url: &str,
) -> Result<Instance, String> {
    let bytes = client
        .get(mrpack_url)
        .header("User-Agent", "TarnLauncher/1.1.0")
        .send()
        .await
        .map_err(|e| format!("Failed downloading modpack: {}", e))?
        .error_for_status()
        .map_err(|e| format!("Modpack HTTP error: {}", e))?
        .bytes()
        .await
        .map_err(|e| format!("Failed reading modpack bytes: {}", e))?;

    let cursor = std::io::Cursor::new(bytes.to_vec());
    let mut archive =
        zip::ZipArchive::new(cursor).map_err(|e| format!("Invalid .mrpack archive: {}", e))?;

    let index_json: Value = {
        let mut idx_file = archive
            .by_name("modrinth.index.json")
            .map_err(|_| "Missing modrinth.index.json in modpack".to_string())?;
        let mut raw = String::new();
        idx_file
            .read_to_string(&mut raw)
            .map_err(|e| format!("Failed reading modrinth.index.json: {}", e))?;
        serde_json::from_str(&raw).map_err(|e| format!("Invalid modrinth.index.json: {}", e))?
    };

    let deps = index_json
        .get("dependencies")
        .and_then(|d| d.as_object())
        .ok_or_else(|| "Missing dependencies in modpack".to_string())?;

    let mc_version = deps
        .get("minecraft")
        .and_then(|v| v.as_str())
        .ok_or_else(|| "Modpack does not specify Minecraft version".to_string())?
        .to_string();

    let (loader, loader_version) = if let Some(v) = deps.get("fabric-loader").and_then(|x| x.as_str()) {
        (ModLoader::Fabric, Some(v.to_string()))
    } else if let Some(v) = deps.get("quilt-loader").and_then(|x| x.as_str()) {
        (ModLoader::Quilt, Some(v.to_string()))
    } else if let Some(v) = deps.get("neoforge").and_then(|x| x.as_str()) {
        (ModLoader::NeoForge, Some(v.to_string()))
    } else if let Some(v) = deps.get("forge").and_then(|x| x.as_str()) {
        (ModLoader::Forge, Some(v.to_string()))
    } else {
        (ModLoader::Fabric, None)
    };

    let instance_id = Uuid::new_v4().to_string();
    let mc_dir = paths.ensure_instance_dirs(&instance_id)?;

    for i in 0..archive.len() {
        let mut entry = archive.by_index(i).map_err(|e| e.to_string())?;
        let name = entry.name().to_string();
        let rel = if let Some(r) = name.strip_prefix("overrides/") {
            r
        } else if let Some(r) = name.strip_prefix("client-overrides/") {
            r
        } else {
            continue;
        };
        if entry.is_dir() || rel.is_empty() || rel.contains("..") {
            continue;
        }
        let dest = mc_dir.join(rel);
        if let Some(p) = dest.parent() {
            fs::create_dir_all(p).ok();
        }
        let mut out = fs::File::create(&dest)
            .map_err(|e| format!("Failed creating override {}: {}", rel, e))?;
        std::io::copy(&mut entry, &mut out)
            .map_err(|e| format!("Failed extracting override {}: {}", rel, e))?;
    }

    let mut downloads: Vec<(String, PathBuf)> = Vec::new();
    if let Some(files) = index_json.get("files").and_then(|f| f.as_array()) {
        for f in files {
            if f.pointer("/env/client").and_then(|v| v.as_str()) == Some("unsupported") {
                continue;
            }
            let Some(rel_path) = f["path"].as_str() else { continue };
            if rel_path.contains("..") || rel_path.starts_with('/') {
                continue;
            }
            let Some(url) = f
                .get("downloads")
                .and_then(|d| d.as_array())
                .and_then(|a| a.first())
                .and_then(|u| u.as_str())
            else {
                continue;
            };
            downloads.push((url.to_string(), mc_dir.join(rel_path)));
        }
    }

    let c = client.clone();
    let results: Vec<Result<(), String>> = stream::iter(downloads)
        .map(|(url, dest)| {
            let client_ref = c.clone();
            async move {
                if let Some(p) = dest.parent() {
                    fs::create_dir_all(p).ok();
                }
                let data = client_ref
                    .get(&url)
                    .header("User-Agent", "TarnLauncher/1.1.0")
                    .send()
                    .await
                    .map_err(|e| format!("Modpack file failed {}: {}", url, e))?
                    .bytes()
                    .await
                    .map_err(|e| format!("Modpack file read error: {}", e))?;
                fs::write(&dest, &data)
                    .map_err(|e| format!("Failed writing {}: {}", dest.display(), e))?;
                Ok(())
            }
        })
        .buffer_unordered(10)
        .collect()
        .await;

    for r in results {
        r?;
    }

    let name = index_json["name"]
        .as_str()
        .filter(|s| !s.trim().is_empty())
        .unwrap_or(pack_title)
        .to_string();

    Ok(Instance {
        id: instance_id,
        name,
        mc_version,
        loader,
        loader_version,
        icon: "pack".to_string(),
        group: "Modpacks".to_string(),
        memory_mb: None,
        java_path: None,
        jvm_args: None,
        playtime_secs: 0,
        last_played: None,
        created_at: Utc::now().to_rfc3339(),
        notes: format!("Installed from Modrinth ({})", pack_title),
    })
}

pub fn list_installed_mods(paths: &LauncherPaths, instance_id: &str) -> Vec<InstalledMod> {
    let mods_dir = paths.instance_mc_dir(instance_id).join("mods");
    let mut out = Vec::new();
    if let Ok(entries) = fs::read_dir(&mods_dir) {
        for entry in entries.flatten() {
            let path = entry.path();
            if !path.is_file() {
                continue;
            }
            let Some(name) = path.file_name().and_then(|n| n.to_str()) else {
                continue;
            };
            if name.ends_with(".jar") || name.ends_with(".jar.disabled") {
                let base = name.trim_end_matches(".disabled");
                let is_shared = paths.mod_library_dir.join(base).exists();
                let size_bytes = entry.metadata().map(|m| m.len()).unwrap_or(0);
                out.push(InstalledMod {
                    filename: name.to_string(),
                    enabled: name.ends_with(".jar"),
                    size_bytes,
                    is_shared,
                });
            }
        }
    }
    out.sort_by(|a, b| a.filename.to_lowercase().cmp(&b.filename.to_lowercase()));
    out
}

pub fn toggle_mod(paths: &LauncherPaths, instance_id: &str, filename: &str) -> Result<String, String> {
    let mods_dir = paths.instance_mc_dir(instance_id).join("mods");
    let src = mods_dir.join(filename);
    if !src.exists() {
        return Err("Mod file not found".to_string());
    }
    let new_name = if let Some(stripped) = filename.strip_suffix(".disabled") {
        stripped.to_string()
    } else {
        format!("{}.disabled", filename)
    };
    let dst = mods_dir.join(&new_name);
    fs::rename(&src, &dst).map_err(|e| format!("Failed toggling mod: {}", e))?;
    Ok(new_name)
}

pub fn delete_mod(paths: &LauncherPaths, instance_id: &str, filename: &str) -> Result<(), String> {
    let mods_dir = paths.instance_mc_dir(instance_id).join("mods");
    let target = mods_dir.join(filename);
    if target.exists() {
        fs::remove_file(&target).map_err(|e| format!("Failed deleting mod: {}", e))?;
    }
    Ok(())
}

fn sanitize_filename(name: &str) -> Result<String, String> {
    PathBuf::from(name)
        .file_name()
        .and_then(|s| s.to_str())
        .map(String::from)
        .ok_or_else(|| "Invalid filename".to_string())
}
