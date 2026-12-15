mod accounts;
mod extras;
mod java;
mod loaders;
mod minecraft;
mod models;
mod modrinth;
mod servers;
mod storage;

use chrono::Utc;
use loaders::LoaderVersionOption;
use models::{
    Account, AppStateData, CustomFontEntry, InstallModResult, InstalledMod, Instance,
    JavaInstallation, LauncherSettings, MinecraftVersionSummary, ModLoader, MsaDeviceCodeResponse,
    ServerProfile, ServerSoftware, SharedMod,
};
use modrinth::{ModrinthSearchPage, ModrinthVersionItem};
use notify::RecommendedWatcher;
use reqwest::Client;
use serde::Serialize;
use servers::{PlayitHandle, RunningServerHandle};
use std::collections::HashMap;
use std::fs;
use std::sync::{Arc, Mutex as StdMutex};
use storage::LauncherPaths;
use tauri::{AppHandle, Manager, State};
use tokio::sync::Mutex as AsyncMutex;
use uuid::Uuid;

pub struct SharedState {
    pub paths: LauncherPaths,
    pub client: Client,
    pub data: Arc<StdMutex<AppStateData>>,
    pub running_pids: Arc<AsyncMutex<HashMap<String, u32>>>,
    pub running_servers: Arc<AsyncMutex<HashMap<String, RunningServerHandle>>>,
    pub playit: Arc<AsyncMutex<Option<PlayitHandle>>>,
    pub watchers: Arc<StdMutex<HashMap<String, RecommendedWatcher>>>,
}

#[derive(Debug, Serialize)]
pub struct LoadedFontAsset {
    pub entry: CustomFontEntry,
    pub data_uri: String,
}

#[derive(Debug, Serialize)]
pub struct PlayitStatusSnapshot {
    pub running: bool,
    pub claim_url: Option<String>,
    pub public_address: Option<String>,
}

#[derive(Debug, Serialize)]
pub struct BootstrapPayload {
    pub state: AppStateData,
    pub custom_font_assets: Vec<LoadedFontAsset>,
    pub background_data_uri: Option<String>,
    pub sidebar_media_data_uri: Option<String>,
    pub running_instance_ids: Vec<String>,
    pub running_server_ids: Vec<String>,
    pub playit_status: PlayitStatusSnapshot,
    pub lan_ip: String,
    pub data_dir: String,
    pub is_portable: bool,
    pub platform: String,
}

#[tauri::command]
async fn get_bootstrap(state: State<'_, SharedState>) -> Result<BootstrapPayload, String> {
    let snapshot = state.data.lock().map_err(|e| e.to_string())?.clone();
    let mut custom_font_assets = Vec::new();
    for f in &snapshot.settings.custom_fonts {
        if let Ok(uri) = state.paths.font_data_uri(f) {
            custom_font_assets.push(LoadedFontAsset {
                entry: f.clone(),
                data_uri: uri,
            });
        }
    }
    let background_data_uri = snapshot
        .settings
        .background_image
        .as_deref()
        .and_then(|bg| state.paths.media_data_uri(bg).ok());
    let sidebar_media_data_uri = snapshot
        .settings
        .sidebar_media
        .as_deref()
        .and_then(|sm| state.paths.media_data_uri(sm).ok());

    let running_instance_ids = state
        .running_pids
        .lock()
        .await
        .keys()
        .cloned()
        .collect::<Vec<_>>();
    let running_server_ids = state
        .running_servers
        .lock()
        .await
        .keys()
        .cloned()
        .collect::<Vec<_>>();
    let playit_status = {
        let g = state.playit.lock().await;
        match g.as_ref() {
            Some(h) => PlayitStatusSnapshot {
                running: true,
                claim_url: h.claim_url.clone(),
                public_address: h.public_address.clone(),
            },
            None => PlayitStatusSnapshot {
                running: false,
                claim_url: None,
                public_address: None,
            },
        }
    };

    Ok(BootstrapPayload {
        state: snapshot,
        custom_font_assets,
        background_data_uri,
        sidebar_media_data_uri,
        running_instance_ids,
        running_server_ids,
        playit_status,
        lan_ip: servers::detect_lan_ip(),
        data_dir: state.paths.root.to_string_lossy().to_string(),
        is_portable: state.paths.is_portable,
        platform: std::env::consts::OS.to_string(),
    })
}

#[tauri::command]
fn save_settings(
    state: State<'_, SharedState>,
    settings: LauncherSettings,
) -> Result<LauncherSettings, String> {
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    guard.settings = settings.clone();
    state.paths.save_state(&guard)?;
    Ok(settings)
}

#[tauri::command]
async fn fetch_mc_versions(
    state: State<'_, SharedState>,
    include_snapshots: bool,
) -> Result<Vec<MinecraftVersionSummary>, String> {
    minecraft::fetch_minecraft_versions(&state.client, &state.paths, include_snapshots).await
}

#[tauri::command]
async fn fetch_loader_versions(
    state: State<'_, SharedState>,
    loader: ModLoader,
    mc_version: String,
) -> Result<Vec<LoaderVersionOption>, String> {
    loaders::fetch_loader_versions(&state.client, &loader, &mc_version).await
}

#[tauri::command]
fn create_instance(
    state: State<'_, SharedState>,
    name: String,
    mc_version: String,
    loader: ModLoader,
    loader_version: Option<String>,
    icon: Option<String>,
    group: Option<String>,
    memory_mb: Option<u32>,
) -> Result<Instance, String> {
    let resolved_name = if name.trim().is_empty() {
        mc_version.clone()
    } else {
        name.trim().to_string()
    };
    let final_loader = if matches!(loader, ModLoader::Vanilla) {
        ModLoader::Fabric
    } else {
        loader
    };
    let instance = Instance {
        id: Uuid::new_v4().to_string(),
        name: resolved_name,
        mc_version,
        loader: final_loader,
        loader_version: loader_version.filter(|s| !s.trim().is_empty()),
        icon: icon
            .filter(|s| !s.trim().is_empty())
            .unwrap_or_else(|| "block".to_string()),
        group: group.unwrap_or_default(),
        memory_mb,
        java_path: None,
        jvm_args: None,
        playtime_secs: 0,
        last_played: None,
        created_at: Utc::now().to_rfc3339(),
        notes: String::new(),
    };
    state.paths.ensure_instance_dirs(&instance.id)?;
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    guard.instances.insert(0, instance.clone());
    state.paths.save_state(&guard)?;
    Ok(instance)
}

#[tauri::command]
fn update_instance(state: State<'_, SharedState>, instance: Instance) -> Result<Instance, String> {
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    if let Some(slot) = guard.instances.iter_mut().find(|i| i.id == instance.id) {
        *slot = instance.clone();
        state.paths.save_state(&guard)?;
        Ok(instance)
    } else {
        Err("Instance not found".to_string())
    }
}

#[tauri::command]
fn delete_instance(state: State<'_, SharedState>, instance_id: String) -> Result<(), String> {
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    guard.instances.retain(|i| i.id != instance_id);
    state.paths.save_state(&guard)?;
    let dir = state.paths.instance_root(&instance_id);
    if dir.exists() {
        fs::remove_dir_all(&dir).map_err(|e| format!("Failed removing instance folder: {}", e))?;
    }
    Ok(())
}

#[tauri::command]
fn open_instance_folder(
    state: State<'_, SharedState>,
    instance_id: String,
    subfolder: Option<String>,
) -> Result<(), String> {
    let mc_dir = state.paths.ensure_instance_dirs(&instance_id)?;
    let target = match subfolder.as_deref() {
        Some(sub) if !sub.is_empty() => mc_dir.join(sub),
        _ => mc_dir,
    };
    extras::open_path_in_os(&target)
}

#[tauri::command]
fn open_data_dir(state: State<'_, SharedState>) -> Result<(), String> {
    extras::open_path_in_os(&state.paths.root)
}

#[tauri::command]
fn open_mod_library_dir(state: State<'_, SharedState>) -> Result<(), String> {
    extras::open_path_in_os(&state.paths.mod_library_dir)
}

#[tauri::command]
fn open_url(url: String) -> Result<(), String> {
    extras::open_url_in_os(&url)
}

#[tauri::command]
async fn convert_instance_to_fabric(
    state: State<'_, SharedState>,
    instance_id: String,
) -> Result<Instance, String> {
    let mc_version = {
        let guard = state.data.lock().map_err(|e| e.to_string())?;
        guard
            .instances
            .iter()
            .find(|i| i.id == instance_id)
            .map(|i| i.mc_version.clone())
            .ok_or_else(|| "Instance not found".to_string())?
    };
    let lver = loaders::fetch_loader_versions(&state.client, &ModLoader::Fabric, &mc_version)
        .await
        .ok()
        .and_then(|v| v.into_iter().next().map(|x| x.version));

    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    let slot = guard
        .instances
        .iter_mut()
        .find(|i| i.id == instance_id)
        .ok_or_else(|| "Instance not found".to_string())?;
    slot.loader = ModLoader::Fabric;
    slot.loader_version = lver;
    let updated = slot.clone();
    state.paths.save_state(&guard)?;
    Ok(updated)
}

fn ensure_instance_is_modded(state: &State<'_, SharedState>, instance_id: &str) -> Result<(), String> {
    let guard = state.data.lock().map_err(|e| e.to_string())?;
    let inst = guard
        .instances
        .iter()
        .find(|i| i.id == instance_id)
        .ok_or_else(|| "Instance not found".to_string())?;
    if matches!(inst.loader, ModLoader::Vanilla) {
        return Err(
            "Vanilla instances cannot load mods. Upgrade this instance to Fabric first.".to_string(),
        );
    }
    Ok(())
}

#[tauri::command]
fn detect_java(state: State<'_, SharedState>) -> Vec<JavaInstallation> {
    java::detect_java_installations(Some(&state.paths.runtimes_dir))
}

#[tauri::command]
fn browse_java() -> Option<String> {
    extras::pick_java_executable()
}

/* ---------- Accounts ---------- */

#[tauri::command]
fn add_offline_account(state: State<'_, SharedState>, username: String) -> Result<Account, String> {
    let acc = accounts::create_offline_account(&username)?;
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    guard.accounts.push(acc.clone());
    guard.active_account_id = Some(acc.id.clone());
    state.paths.save_state(&guard)?;
    Ok(acc)
}

#[tauri::command]
async fn login_elyby_account(
    state: State<'_, SharedState>,
    login: String,
    password: String,
) -> Result<Account, String> {
    let acc = accounts::login_elyby(&state.client, &login, &password).await?;
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    guard.accounts.push(acc.clone());
    guard.active_account_id = Some(acc.id.clone());
    state.paths.save_state(&guard)?;
    Ok(acc)
}

#[tauri::command]
async fn login_authlib_account(
    state: State<'_, SharedState>,
    server_url: String,
    login: String,
    password: String,
) -> Result<Account, String> {
    let acc = accounts::login_custom_authlib(&state.client, &server_url, &login, &password).await?;
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    guard.accounts.push(acc.clone());
    guard.active_account_id = Some(acc.id.clone());
    state.paths.save_state(&guard)?;
    Ok(acc)
}

#[tauri::command]
async fn start_msa_login(
    state: State<'_, SharedState>,
    client_id: Option<String>,
) -> Result<MsaDeviceCodeResponse, String> {
    let cid = client_id
        .filter(|s| !s.trim().is_empty())
        .or_else(|| {
            state
                .data
                .lock()
                .ok()
                .and_then(|g| g.settings.msa_client_id.clone())
        })
        .unwrap_or_default();
    accounts::start_msa_device_code(&state.client, &cid).await
}

#[tauri::command]
async fn poll_msa_login(
    state: State<'_, SharedState>,
    client_id: Option<String>,
    device_code: String,
) -> Result<Option<Account>, String> {
    let cid = client_id
        .filter(|s| !s.trim().is_empty())
        .or_else(|| {
            state
                .data
                .lock()
                .ok()
                .and_then(|g| g.settings.msa_client_id.clone())
        })
        .unwrap_or_default();
    if let Some(acc) = accounts::poll_msa_device_code(&state.client, &cid, &device_code).await? {
        let mut guard = state.data.lock().map_err(|e| e.to_string())?;
        guard.accounts.push(acc.clone());
        guard.active_account_id = Some(acc.id.clone());
        state.paths.save_state(&guard)?;
        return Ok(Some(acc));
    }
    Ok(None)
}

#[tauri::command]
fn set_active_account(state: State<'_, SharedState>, account_id: String) -> Result<(), String> {
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    if !guard.accounts.iter().any(|a| a.id == account_id) {
        return Err("Account not found".to_string());
    }
    guard.active_account_id = Some(account_id);
    state.paths.save_state(&guard)?;
    Ok(())
}

#[tauri::command]
fn delete_account(state: State<'_, SharedState>, account_id: String) -> Result<(), String> {
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    guard.accounts.retain(|a| a.id != account_id);
    if guard.active_account_id.as_deref() == Some(&account_id) {
        guard.active_account_id = guard.accounts.first().map(|a| a.id.clone());
    }
    state.paths.save_state(&guard)?;
    Ok(())
}

/* ---------- Game Launch ---------- */

#[tauri::command]
async fn launch_instance(
    app: AppHandle,
    state: State<'_, SharedState>,
    instance_id: String,
) -> Result<u32, String> {
    {
        let running = state.running_pids.lock().await;
        if running.contains_key(&instance_id) {
            return Err("This instance is already running".to_string());
        }
    }

    let (instance, account, settings) = {
        let guard = state.data.lock().map_err(|e| e.to_string())?;
        let inst = guard
            .instances
            .iter()
            .find(|i| i.id == instance_id)
            .cloned()
            .ok_or_else(|| "Instance not found".to_string())?;
        let acc = guard
            .active_account_id
            .as_ref()
            .and_then(|aid| guard.accounts.iter().find(|a| &a.id == aid))
            .or_else(|| guard.accounts.first())
            .cloned()
            .ok_or_else(|| {
                "No account selected. Add an Offline, Ely.by, Authlib, or Microsoft account first."
                    .to_string()
            })?;
        (inst, acc, guard.settings.clone())
    };

    if settings.auto_copy_screenshots {
        let shots_dir = state.paths.instance_mc_dir(&instance_id).join("screenshots");
        if let Some(watcher) =
            extras::start_screenshot_watcher(app.clone(), instance_id.clone(), shots_dir)
        {
            if let Ok(mut wmap) = state.watchers.lock() {
                wmap.insert(instance_id.clone(), watcher);
            }
        }
    }

    let data_arc = state.data.clone();
    let paths_clone = state.paths.clone();
    let watchers_arc = state.watchers.clone();
    let on_exit = Arc::new(move |iid: String, elapsed: u64| {
        if let Ok(mut wmap) = watchers_arc.lock() {
            wmap.remove(&iid);
        }
        if let Ok(mut guard) = data_arc.lock() {
            if let Some(inst) = guard.instances.iter_mut().find(|i| i.id == iid) {
                inst.playtime_secs += elapsed;
                inst.last_played = Some(Utc::now().to_rfc3339());
            }
            let _ = paths_clone.save_state(&guard);
        }
    });

    let pid = minecraft::launch_instance(
        app.clone(),
        state.client.clone(),
        state.paths.clone(),
        instance,
        account,
        settings.clone(),
        state.running_pids.clone(),
        on_exit,
    )
    .await?;

    if settings.close_on_launch {
        if let Some(win) = app.get_webview_window("main") {
            let _ = win.minimize();
        }
    }

    Ok(pid)
}

#[tauri::command]
async fn stop_instance(state: State<'_, SharedState>, instance_id: String) -> Result<(), String> {
    let pid = {
        let map = state.running_pids.lock().await;
        map.get(&instance_id).copied()
    };
    if let Some(pid) = pid {
        minecraft::kill_process(pid)?;
    }
    Ok(())
}

/* ---------- Modrinth, Shared Mod Library, Auto-Dependencies & Local Mods ---------- */

#[tauri::command]
async fn search_modrinth(
    state: State<'_, SharedState>,
    query: String,
    project_type: String,
    mc_version: Option<String>,
    loader: Option<String>,
    index: Option<String>,
    offset: Option<u32>,
    limit: Option<u32>,
) -> Result<ModrinthSearchPage, String> {
    modrinth::search_modrinth(
        &state.client,
        &query,
        &project_type,
        mc_version.as_deref(),
        loader.as_deref(),
        index.as_deref().unwrap_or("relevance"),
        offset.unwrap_or(0),
        limit.unwrap_or(24),
    )
    .await
}

#[tauri::command]
async fn get_modrinth_versions(
    state: State<'_, SharedState>,
    project_id: String,
    mc_version: Option<String>,
    loader: Option<String>,
) -> Result<Vec<ModrinthVersionItem>, String> {
    modrinth::get_project_versions(
        &state.client,
        &project_id,
        mc_version.as_deref(),
        loader.as_deref(),
    )
    .await
}

#[tauri::command]
async fn install_modrinth_mod_smart(
    state: State<'_, SharedState>,
    project_id: String,
    project_title: String,
    mc_version: Option<String>,
    loader: Option<String>,
    apply_instance_id: Option<String>,
) -> Result<InstallModResult, String> {
    if let Some(ref iid) = apply_instance_id {
        ensure_instance_is_modded(&state, iid)?;
    }
    let (entries, dep_names) = modrinth::download_mod_with_dependencies(
        &state.client,
        &state.paths,
        &project_id,
        &project_title,
        mc_version.as_deref(),
        loader.as_deref(),
        apply_instance_id.as_deref(),
    )
    .await?;

    let main_name = entries
        .first()
        .map(|e| e.title.clone())
        .unwrap_or_else(|| project_title.clone());

    {
        let mut guard = state.data.lock().map_err(|e| e.to_string())?;
        for entry in entries {
            if let Some(existing) = guard
                .shared_mods
                .iter_mut()
                .find(|m| m.filename == entry.filename)
            {
                *existing = entry;
            } else {
                guard.shared_mods.insert(0, entry);
            }
        }
        state.paths.save_state(&guard)?;
    }

    Ok(InstallModResult {
        main_mod: main_name,
        dependencies: dep_names,
        applied_to_instance: apply_instance_id,
    })
}

#[tauri::command]
async fn install_modrinth_item(
    state: State<'_, SharedState>,
    instance_id: String,
    project_type: String,
    download_url: String,
    filename: String,
) -> Result<String, String> {
    modrinth::install_modrinth_asset_file(
        &state.client,
        &state.paths,
        &instance_id,
        &project_type,
        &download_url,
        &filename,
    )
    .await
}

#[tauri::command]
async fn install_modpack(
    state: State<'_, SharedState>,
    pack_title: String,
    mrpack_url: String,
) -> Result<Instance, String> {
    let inst =
        modrinth::install_modrinth_modpack(&state.client, &state.paths, &pack_title, &mrpack_url)
            .await?;
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    guard.instances.insert(0, inst.clone());
    state.paths.save_state(&guard)?;
    Ok(inst)
}

#[tauri::command]
fn import_local_mods(
    state: State<'_, SharedState>,
    apply_instance_id: Option<String>,
) -> Result<Vec<SharedMod>, String> {
    if let Some(ref iid) = apply_instance_id {
        ensure_instance_is_modded(&state, iid)?;
    }
    let imported =
        modrinth::import_local_mod_jars(&state.paths, apply_instance_id.as_deref())?;
    if !imported.is_empty() {
        let mut guard = state.data.lock().map_err(|e| e.to_string())?;
        for item in &imported {
            if let Some(slot) = guard
                .shared_mods
                .iter_mut()
                .find(|m| m.filename == item.filename)
            {
                *slot = item.clone();
            } else {
                guard.shared_mods.insert(0, item.clone());
            }
        }
        state.paths.save_state(&guard)?;
    }
    Ok(imported)
}

#[tauri::command]
fn apply_shared_mod_to_instance(
    state: State<'_, SharedState>,
    instance_id: String,
    filename: String,
) -> Result<(), String> {
    ensure_instance_is_modded(&state, &instance_id)?;
    modrinth::apply_shared_mod(&state.paths, &instance_id, &filename)
}

#[tauri::command]
fn remove_shared_mod_from_instance(
    state: State<'_, SharedState>,
    instance_id: String,
    filename: String,
) -> Result<(), String> {
    modrinth::remove_shared_mod_from_instance(&state.paths, &instance_id, &filename)
}

#[tauri::command]
fn delete_shared_mod(state: State<'_, SharedState>, mod_id: String) -> Result<(), String> {
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    if let Some(pos) = guard.shared_mods.iter().position(|m| m.id == mod_id) {
        let removed = guard.shared_mods.remove(pos);
        let path = state.paths.mod_library_dir.join(&removed.filename);
        let _ = fs::remove_file(path);
        state.paths.save_state(&guard)?;
    }
    Ok(())
}

#[tauri::command]
fn list_instance_mods(state: State<'_, SharedState>, instance_id: String) -> Vec<InstalledMod> {
    modrinth::list_installed_mods(&state.paths, &instance_id)
}

#[tauri::command]
fn toggle_instance_mod(
    state: State<'_, SharedState>,
    instance_id: String,
    filename: String,
) -> Result<String, String> {
    modrinth::toggle_mod(&state.paths, &instance_id, &filename)
}

#[tauri::command]
fn delete_instance_mod(
    state: State<'_, SharedState>,
    instance_id: String,
    filename: String,
) -> Result<(), String> {
    modrinth::delete_mod(&state.paths, &instance_id, &filename)
}

/* ---------- Server Hosting & playit.gg Tunnel ---------- */

#[tauri::command]
async fn fetch_server_versions(
    state: State<'_, SharedState>,
    software: ServerSoftware,
) -> Result<Vec<String>, String> {
    servers::fetch_server_versions(&state.client, &state.paths, &software).await
}

#[tauri::command]
fn create_server(
    state: State<'_, SharedState>,
    name: String,
    software: ServerSoftware,
    mc_version: String,
    memory_mb: u32,
    port: u16,
    max_players: u32,
    motd: String,
    online_mode: bool,
    eula_accepted: bool,
) -> Result<ServerProfile, String> {
    let default_name = format!(
        "{} {}",
        match software {
            ServerSoftware::Paper => "Paper",
            ServerSoftware::Fabric => "Fabric",
            ServerSoftware::Purpur => "Purpur",
        },
        mc_version
    );
    let profile = ServerProfile {
        id: Uuid::new_v4().to_string(),
        name: if name.trim().is_empty() {
            default_name
        } else {
            name.trim().to_string()
        },
        software,
        mc_version,
        memory_mb: memory_mb.max(1024),
        port,
        max_players: max_players.max(1),
        motd: if motd.trim().is_empty() {
            "Minecraft Server hosted with Tarn".to_string()
        } else {
            motd.trim().to_string()
        },
        online_mode,
        eula_accepted,
        created_at: Utc::now().to_rfc3339(),
    };

    fs::create_dir_all(state.paths.server_dir(&profile.id))
        .map_err(|e| format!("Failed creating server directory: {}", e))?;

    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    guard.servers.insert(0, profile.clone());
    state.paths.save_state(&guard)?;
    Ok(profile)
}

#[tauri::command]
fn delete_server(state: State<'_, SharedState>, server_id: String) -> Result<(), String> {
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    guard.servers.retain(|s| s.id != server_id);
    state.paths.save_state(&guard)?;
    let dir = state.paths.server_dir(&server_id);
    if dir.exists() {
        fs::remove_dir_all(&dir).map_err(|e| format!("Failed removing server folder: {}", e))?;
    }
    Ok(())
}

#[tauri::command]
fn open_server_folder(state: State<'_, SharedState>, server_id: String) -> Result<(), String> {
    let dir = state.paths.server_dir(&server_id);
    fs::create_dir_all(&dir).ok();
    extras::open_path_in_os(&dir)
}

#[tauri::command]
async fn start_server(
    app: AppHandle,
    state: State<'_, SharedState>,
    server_id: String,
) -> Result<u32, String> {
    let (server, settings) = {
        let guard = state.data.lock().map_err(|e| e.to_string())?;
        let s = guard
            .servers
            .iter()
            .find(|x| x.id == server_id)
            .cloned()
            .ok_or_else(|| "Server not found".to_string())?;
        (s, guard.settings.clone())
    };
    servers::start_server(
        app,
        state.client.clone(),
        state.paths.clone(),
        server,
        settings,
        state.running_servers.clone(),
    )
    .await
}

#[tauri::command]
async fn stop_server(
    state: State<'_, SharedState>,
    server_id: String,
    force: bool,
) -> Result<(), String> {
    servers::stop_server(&state.running_servers, &server_id, force).await
}

#[tauri::command]
async fn send_server_command(
    state: State<'_, SharedState>,
    server_id: String,
    command: String,
) -> Result<(), String> {
    servers::send_server_command(&state.running_servers, &server_id, &command).await
}

#[tauri::command]
async fn start_playit(app: AppHandle, state: State<'_, SharedState>) -> Result<(), String> {
    servers::start_playit_tunnel(
        app,
        state.client.clone(),
        state.paths.clone(),
        state.playit.clone(),
    )
    .await
}

#[tauri::command]
async fn stop_playit(state: State<'_, SharedState>) -> Result<(), String> {
    servers::stop_playit_tunnel(&state.playit).await
}

#[tauri::command]
fn list_server_mods(state: State<'_, SharedState>, server_id: String) -> Vec<InstalledMod> {
    servers::list_server_mods(&state.paths, &server_id)
}

#[tauri::command]
fn apply_shared_mod_to_server(
    state: State<'_, SharedState>,
    server_id: String,
    filename: String,
) -> Result<(), String> {
    servers::apply_shared_mod_to_server(&state.paths, &server_id, &filename)
}

#[tauri::command]
fn remove_shared_mod_from_server(
    state: State<'_, SharedState>,
    server_id: String,
    filename: String,
) -> Result<(), String> {
    servers::remove_shared_mod_from_server(&state.paths, &server_id, &filename)
}

#[tauri::command]
fn toggle_server_mod(
    state: State<'_, SharedState>,
    server_id: String,
    filename: String,
) -> Result<String, String> {
    servers::toggle_server_mod(&state.paths, &server_id, &filename)
}

#[tauri::command]
fn delete_server_mod(
    state: State<'_, SharedState>,
    server_id: String,
    filename: String,
) -> Result<(), String> {
    servers::delete_server_mod(&state.paths, &server_id, &filename)
}

#[tauri::command]
fn import_local_mods_to_server(
    state: State<'_, SharedState>,
    server_id: String,
) -> Result<Vec<SharedMod>, String> {
    let imported = modrinth::import_local_mod_jars(&state.paths, None)?;
    if !imported.is_empty() {
        {
            let mut guard = state.data.lock().map_err(|e| e.to_string())?;
            for item in &imported {
                if let Some(slot) = guard
                    .shared_mods
                    .iter_mut()
                    .find(|m| m.filename == item.filename)
                {
                    *slot = item.clone();
                } else {
                    guard.shared_mods.insert(0, item.clone());
                }
            }
            state.paths.save_state(&guard)?;
        }
        for item in &imported {
            servers::apply_shared_mod_to_server(&state.paths, &server_id, &item.filename)?;
        }
    }
    Ok(imported)
}

#[tauri::command]
fn sync_instance_mods_to_server(
    state: State<'_, SharedState>,
    instance_id: String,
    server_id: String,
) -> Result<usize, String> {
    servers::sync_instance_mods_to_server(&state.paths, &instance_id, &server_id)
}

/* ---------- Extras & Customization ---------- */

#[tauri::command]
fn random_username() -> String {
    extras::generate_random_username()
}

#[tauri::command]
fn import_custom_font(state: State<'_, SharedState>) -> Result<Option<LoadedFontAsset>, String> {
    let Some((entry, data_uri)) = extras::pick_and_import_font(&state.paths)? else {
        return Ok(None);
    };
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    guard.settings.custom_fonts.push(entry.clone());
    guard.settings.font_family = entry.name.clone();
    state.paths.save_state(&guard)?;
    Ok(Some(LoadedFontAsset { entry, data_uri }))
}

#[tauri::command]
fn remove_custom_font(state: State<'_, SharedState>, font_id: String) -> Result<(), String> {
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    if let Some(pos) = guard
        .settings
        .custom_fonts
        .iter()
        .position(|f| f.id == font_id)
    {
        let removed = guard.settings.custom_fonts.remove(pos);
        let path = state.paths.fonts_dir.join(&removed.filename);
        let _ = fs::remove_file(path);
        if guard.settings.font_family == removed.name {
            guard.settings.font_family = "Inter".to_string();
        }
        state.paths.save_state(&guard)?;
    }
    Ok(())
}

#[tauri::command]
fn import_background_image(
    state: State<'_, SharedState>,
) -> Result<Option<(String, String)>, String> {
    let Some((filename, data_uri)) =
        extras::pick_and_import_media(&state.paths, "bg", "Choose Background Image or GIF")?
    else {
        return Ok(None);
    };
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    if let Some(old) = guard.settings.background_image.take() {
        let _ = fs::remove_file(state.paths.media_dir.join(old));
    }
    guard.settings.background_image = Some(filename.clone());
    state.paths.save_state(&guard)?;
    Ok(Some((filename, data_uri)))
}

#[tauri::command]
fn clear_background_image(state: State<'_, SharedState>) -> Result<(), String> {
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    if let Some(old) = guard.settings.background_image.take() {
        let _ = fs::remove_file(state.paths.media_dir.join(old));
    }
    state.paths.save_state(&guard)?;
    Ok(())
}

#[tauri::command]
fn import_sidebar_media(
    state: State<'_, SharedState>,
) -> Result<Option<(String, String)>, String> {
    let Some((filename, data_uri)) =
        extras::pick_and_import_media(&state.paths, "sidebar", "Choose Sidebar Image or GIF")?
    else {
        return Ok(None);
    };
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    if let Some(old) = guard.settings.sidebar_media.take() {
        let _ = fs::remove_file(state.paths.media_dir.join(old));
    }
    guard.settings.sidebar_media = Some(filename.clone());
    state.paths.save_state(&guard)?;
    Ok(Some((filename, data_uri)))
}

#[tauri::command]
fn clear_sidebar_media(state: State<'_, SharedState>) -> Result<(), String> {
    let mut guard = state.data.lock().map_err(|e| e.to_string())?;
    if let Some(old) = guard.settings.sidebar_media.take() {
        let _ = fs::remove_file(state.paths.media_dir.join(old));
    }
    state.paths.save_state(&guard)?;
    Ok(())
}

pub fn run() {
    let paths = LauncherPaths::init().expect("Failed initializing Tarn data directory");
    let initial_data = paths.load_state();
    let client = Client::builder()
        .user_agent("TarnLauncher/1.1.0")
        .build()
        .expect("Failed building HTTP client");

    let shared = SharedState {
        paths,
        client,
        data: Arc::new(StdMutex::new(initial_data)),
        running_pids: Arc::new(AsyncMutex::new(HashMap::new())),
        running_servers: Arc::new(AsyncMutex::new(HashMap::new())),
        playit: Arc::new(AsyncMutex::new(None)),
        watchers: Arc::new(StdMutex::new(HashMap::new())),
    };

    tauri::Builder::default()
        .manage(shared)
        .invoke_handler(tauri::generate_handler![
            get_bootstrap,
            save_settings,
            fetch_mc_versions,
            fetch_loader_versions,
            create_instance,
            update_instance,
            delete_instance,
            open_instance_folder,
            open_data_dir,
            open_mod_library_dir,
            open_url,
            convert_instance_to_fabric,
            detect_java,
            browse_java,
            add_offline_account,
            login_elyby_account,
            login_authlib_account,
            start_msa_login,
            poll_msa_login,
            set_active_account,
            delete_account,
            launch_instance,
            stop_instance,
            search_modrinth,
            get_modrinth_versions,
            install_modrinth_mod_smart,
            install_modrinth_item,
            install_modpack,
            import_local_mods,
            apply_shared_mod_to_instance,
            remove_shared_mod_from_instance,
            delete_shared_mod,
            list_instance_mods,
            toggle_instance_mod,
            delete_instance_mod,
            fetch_server_versions,
            create_server,
            delete_server,
            open_server_folder,
            start_server,
            stop_server,
            send_server_command,
            start_playit,
            stop_playit,
            list_server_mods,
            apply_shared_mod_to_server,
            remove_shared_mod_from_server,
            toggle_server_mod,
            delete_server_mod,
            import_local_mods_to_server,
            sync_instance_mods_to_server,
            random_username,
            import_custom_font,
            remove_custom_font,
            import_background_image,
            clear_background_image,
            import_sidebar_media,
            clear_sidebar_media,
        ])
        .run(tauri::generate_context!())
        .expect("Error while running Tarn");
}
