use crate::java;
use crate::loaders;
use crate::minecraft;
use crate::models::{
    InstalledMod, LauncherSettings, ModLoader, PlayitEvent, ServerExitEvent, ServerLogEvent,
    ServerProfile, ServerSoftware,
};
use crate::storage::{link_or_copy, LauncherPaths};
use reqwest::Client;
use serde_json::Value;
use std::collections::HashMap;
use std::fs;
use std::net::UdpSocket;
use std::path::{Path, PathBuf};
use std::process::Stdio;
use std::sync::Arc;
use tauri::{AppHandle, Emitter};
use tokio::io::{AsyncBufReadExt, AsyncWriteExt, BufReader};
use tokio::process::{ChildStdin, Command};
use tokio::sync::Mutex;

pub struct RunningServerHandle {
    pub pid: u32,
    pub stdin: ChildStdin,
}

pub struct PlayitHandle {
    pub pid: u32,
    pub claim_url: Option<String>,
    pub public_address: Option<String>,
}

/// Detects the machine's local LAN IPv4 address without sending any network packets.
pub fn detect_lan_ip() -> String {
    if let Ok(sock) = UdpSocket::bind("0.0.0.0:0") {
        if sock.connect("8.8.8.8:80").is_ok() {
            if let Ok(addr) = sock.local_addr() {
                return addr.ip().to_string();
            }
        }
    }
    "127.0.0.1".to_string()
}

pub async fn fetch_server_versions(
    client: &Client,
    paths: &LauncherPaths,
    software: &ServerSoftware,
) -> Result<Vec<String>, String> {
    match software {
        ServerSoftware::Paper => {
            let data: Value = client
                .get("https://fill.papermc.io/v3/projects/paper")
                .header("User-Agent", "TarnLauncher/1.2.0")
                .send()
                .await
                .map_err(|e| format!("Paper API request failed: {}", e))?
                .json()
                .await
                .map_err(|e| format!("Invalid Paper API JSON: {}", e))?;

            let mut out = Vec::new();
            if let Some(obj) = data.get("versions").and_then(|v| v.as_object()) {
                for arr in obj.values() {
                    if let Some(list) = arr.as_array() {
                        for item in list {
                            if let Some(s) = item.as_str() {
                                out.push(s.to_string());
                            }
                        }
                    }
                }
            } else if let Some(list) = data.get("versions").and_then(|v| v.as_array()) {
                for item in list.iter().rev() {
                    if let Some(s) = item.as_str() {
                        out.push(s.to_string());
                    }
                }
            }
            if out.is_empty() {
                out = vec!["1.21.4".to_string(), "1.21.1".to_string(), "1.20.4".to_string()];
            }
            Ok(out)
        }
        ServerSoftware::Purpur => {
            let data: Value = client
                .get("https://api.purpurmc.org/v2/purpur")
                .header("User-Agent", "TarnLauncher/1.2.0")
                .send()
                .await
                .map_err(|e| format!("Purpur API request failed: {}", e))?
                .json()
                .await
                .map_err(|e| format!("Invalid Purpur API JSON: {}", e))?;

            let mut out = Vec::new();
            if let Some(arr) = data.get("versions").and_then(|v| v.as_array()) {
                for item in arr.iter().rev() {
                    if let Some(s) = item.as_str() {
                        out.push(s.to_string());
                    }
                }
            }
            Ok(out)
        }
        ServerSoftware::Fabric => {
            let vers = minecraft::fetch_minecraft_versions(client, paths, false).await?;
            Ok(vers.into_iter().take(40).map(|v| v.id).collect())
        }
    }
}

fn emit_server_log(app: &AppHandle, server_id: &str, stream: &str, line: &str) {
    let _ = app.emit(
        "server-log",
        ServerLogEvent {
            server_id: server_id.to_string(),
            stream: stream.to_string(),
            line: line.to_string(),
        },
    );
}

pub async fn start_server(
    app: AppHandle,
    client: Client,
    paths: LauncherPaths,
    server: ServerProfile,
    settings: LauncherSettings,
    running_servers: Arc<Mutex<HashMap<String, RunningServerHandle>>>,
) -> Result<u32, String> {
    let sid = server.id.clone();
    {
        let guard = running_servers.lock().await;
        if guard.contains_key(&sid) {
            return Err("This server is already running".to_string());
        }
    }

    if !server.eula_accepted {
        return Err("You must accept the Minecraft EULA before starting the server.".to_string());
    }

    let dir = paths.server_dir(&sid);
    fs::create_dir_all(&dir).map_err(|e| format!("Failed creating server folder: {}", e))?;
    if matches!(server.software, ServerSoftware::Fabric) {
        fs::create_dir_all(dir.join("mods")).ok();
    } else {
        fs::create_dir_all(dir.join("plugins")).ok();
    }

    fs::write(dir.join("eula.txt"), "eula=true\n")
        .map_err(|e| format!("Failed writing eula.txt: {}", e))?;
    write_server_properties(&dir.join("server.properties"), &server)?;

    let required_java = java::recommended_java_major(&server.mc_version);
    emit_server_log(
        &app,
        &sid,
        "info",
        &format!(
            "[Tarn] Checking Java {} runtime for {} {}...",
            required_java,
            software_label(&server.software),
            server.mc_version
        ),
    );

    let app_j = app.clone();
    let sid_j = sid.clone();
    let java_path = java::ensure_java_for_version(
        &client,
        &paths,
        required_java,
        settings.default_java_path.as_deref(),
        settings.auto_download_java,
        move |msg, _pct| {
            emit_server_log(&app_j, &sid_j, "info", &format!("[Tarn/Java] {}", msg));
        },
    )
    .await?;

    let jar_path = dir.join("server.jar");
    if !jar_path.exists() {
        emit_server_log(
            &app,
            &sid,
            "info",
            &format!(
                "[Tarn] Downloading {} {} server JAR...",
                software_label(&server.software),
                server.mc_version
            ),
        );
        download_server_jar(&client, &server, &jar_path).await?;
    }

    let mem = server.memory_mb.max(1024);
    emit_server_log(
        &app,
        &sid,
        "info",
        &format!(
            "[Tarn] Starting server on port {} ({} MB RAM, online-mode={})...",
            server.port, mem, server.online_mode
        ),
    );

    let mut cmd = Command::new(&java_path);
    cmd.current_dir(&dir)
        .args([
            format!("-Xms{}M", (mem / 2).max(512)),
            format!("-Xmx{}M", mem),
            "-XX:+UseG1GC".to_string(),
            "-jar".to_string(),
            "server.jar".to_string(),
            "nogui".to_string(),
        ])
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());

    #[cfg(target_os = "windows")]
    cmd.creation_flags(0x08000000);

    let mut child = cmd
        .spawn()
        .map_err(|e| format!("Failed starting server JVM: {}", e))?;

    let pid = child.id().unwrap_or(0);
    let stdin = child
        .stdin
        .take()
        .ok_or_else(|| "Failed capturing server stdin".to_string())?;
    let stdout = child.stdout.take();
    let stderr = child.stderr.take();

    {
        let mut guard = running_servers.lock().await;
        guard.insert(sid.clone(), RunningServerHandle { pid, stdin });
    }

    if let Some(out) = stdout {
        let a = app.clone();
        let s = sid.clone();
        tokio::spawn(async move {
            let mut lines = BufReader::new(out).lines();
            while let Ok(Some(line)) = lines.next_line().await {
                emit_server_log(&a, &s, "stdout", &line);
            }
        });
    }

    if let Some(err) = stderr {
        let a = app.clone();
        let s = sid.clone();
        tokio::spawn(async move {
            let mut lines = BufReader::new(err).lines();
            while let Ok(Some(line)) = lines.next_line().await {
                emit_server_log(&a, &s, "stderr", &line);
            }
        });
    }

    let app_exit = app.clone();
    let sid_exit = sid.clone();
    let map_clone = running_servers.clone();
    tokio::spawn(async move {
        let status = child.wait().await.ok();
        let code = status.and_then(|s| s.code());
        {
            let mut guard = map_clone.lock().await;
            guard.remove(&sid_exit);
        }
        let _ = app_exit.emit(
            "server-exit",
            ServerExitEvent {
                server_id: sid_exit,
                exit_code: code,
            },
        );
    });

    Ok(pid)
}

pub async fn send_server_command(
    running_servers: &Arc<Mutex<HashMap<String, RunningServerHandle>>>,
    server_id: &str,
    command: &str,
) -> Result<(), String> {
    let mut guard = running_servers.lock().await;
    let handle = guard
        .get_mut(server_id)
        .ok_or_else(|| "Server is not running".to_string())?;
    let line = format!("{}\n", command.trim());
    handle
        .stdin
        .write_all(line.as_bytes())
        .await
        .map_err(|e| format!("Failed writing command to server: {}", e))?;
    handle.stdin.flush().await.ok();
    Ok(())
}

pub async fn stop_server(
    running_servers: &Arc<Mutex<HashMap<String, RunningServerHandle>>>,
    server_id: &str,
    force: bool,
) -> Result<(), String> {
    if !force {
        if send_server_command(running_servers, server_id, "stop")
            .await
            .is_ok()
        {
            return Ok(());
        }
    }
    let pid = {
        let guard = running_servers.lock().await;
        guard.get(server_id).map(|h| h.pid)
    };
    if let Some(pid) = pid {
        minecraft::kill_process(pid)?;
    }
    Ok(())
}

/* ---------- Fabric Server Mod Management ---------- */

pub fn list_server_mods(paths: &LauncherPaths, server_id: &str) -> Vec<InstalledMod> {
    let mods_dir = paths.server_dir(server_id).join("mods");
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

pub fn apply_shared_mod_to_server(
    paths: &LauncherPaths,
    server_id: &str,
    filename: &str,
) -> Result<(), String> {
    let safe_name = PathBuf::from(filename)
        .file_name()
        .and_then(|s| s.to_str())
        .ok_or_else(|| "Invalid filename".to_string())?
        .to_string();
    let src = paths.mod_library_dir.join(&safe_name);
    if !src.exists() {
        return Err(format!("Mod {} not found in shared library", safe_name));
    }
    let mods_dir = paths.server_dir(server_id).join("mods");
    fs::create_dir_all(&mods_dir).map_err(|e| format!("Failed creating server mods dir: {}", e))?;
    let disabled = mods_dir.join(format!("{}.disabled", safe_name));
    if disabled.exists() {
        let _ = fs::remove_file(disabled);
    }
    link_or_copy(&src, &mods_dir.join(&safe_name))
}

pub fn remove_shared_mod_from_server(
    paths: &LauncherPaths,
    server_id: &str,
    filename: &str,
) -> Result<(), String> {
    let safe_name = PathBuf::from(filename)
        .file_name()
        .and_then(|s| s.to_str())
        .ok_or_else(|| "Invalid filename".to_string())?
        .to_string();
    let mods_dir = paths.server_dir(server_id).join("mods");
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

pub fn toggle_server_mod(
    paths: &LauncherPaths,
    server_id: &str,
    filename: &str,
) -> Result<String, String> {
    let mods_dir = paths.server_dir(server_id).join("mods");
    let src = mods_dir.join(filename);
    if !src.exists() {
        return Err("Mod file not found".to_string());
    }
    let new_name = if let Some(stripped) = filename.strip_suffix(".disabled") {
        stripped.to_string()
    } else {
        format!("{}.disabled", filename)
    };
    fs::rename(&src, mods_dir.join(&new_name)).map_err(|e| format!("Failed toggling mod: {}", e))?;
    Ok(new_name)
}

pub fn delete_server_mod(
    paths: &LauncherPaths,
    server_id: &str,
    filename: &str,
) -> Result<(), String> {
    let target = paths.server_dir(server_id).join("mods").join(filename);
    if target.exists() {
        fs::remove_file(&target).map_err(|e| format!("Failed deleting server mod: {}", e))?;
    }
    Ok(())
}

pub fn sync_instance_mods_to_server(
    paths: &LauncherPaths,
    instance_id: &str,
    server_id: &str,
) -> Result<usize, String> {
    let src_dir = paths.instance_mc_dir(instance_id).join("mods");
    let dst_dir = paths.server_dir(server_id).join("mods");
    fs::create_dir_all(&dst_dir).map_err(|e| format!("Failed creating server mods dir: {}", e))?;

    let mut count = 0usize;
    if let Ok(entries) = fs::read_dir(&src_dir) {
        for entry in entries.flatten() {
            let p = entry.path();
            if !p.is_file() {
                continue;
            }
            if let Some(name) = p.file_name().and_then(|s| s.to_str()) {
                if name.ends_with(".jar") {
                    link_or_copy(&p, &dst_dir.join(name))?;
                    count += 1;
                }
            }
        }
    }
    Ok(count)
}

async fn download_server_jar(
    client: &Client,
    server: &ServerProfile,
    dest: &PathBuf,
) -> Result<(), String> {
    let url = match server.software {
        ServerSoftware::Paper => {
            let api = format!(
                "https://fill.papermc.io/v3/projects/paper/versions/{}/builds/latest",
                urlencoding::encode(&server.mc_version)
            );
            let b: Value = client
                .get(&api)
                .header("User-Agent", "TarnLauncher/1.2.0")
                .send()
                .await
                .map_err(|e| format!("Paper build query failed: {}", e))?
                .error_for_status()
                .map_err(|e| format!("No Paper build found for {}: {}", server.mc_version, e))?
                .json()
                .await
                .map_err(|e| format!("Invalid Paper build JSON: {}", e))?;
            b.pointer("/downloads/server:default/url")
                .and_then(|v| v.as_str())
                .ok_or_else(|| format!("Paper {} download URL missing", server.mc_version))?
                .to_string()
        }
        ServerSoftware::Purpur => {
            format!(
                "https://api.purpurmc.org/v2/purpur/{}/latest/download",
                urlencoding::encode(&server.mc_version)
            )
        }
        ServerSoftware::Fabric => {
            let loader_vers =
                loaders::fetch_loader_versions(client, &ModLoader::Fabric, &server.mc_version)
                    .await?;
            let lver = loader_vers
                .first()
                .map(|v| v.version.clone())
                .ok_or_else(|| format!("No Fabric loader for {}", server.mc_version))?;
            let inst_json: Value = client
                .get("https://meta.fabricmc.net/v2/versions/installer")
                .send()
                .await
                .map_err(|e| format!("Fabric installer meta failed: {}", e))?
                .json()
                .await
                .map_err(|e| format!("Invalid Fabric installer JSON: {}", e))?;
            let iver = inst_json
                .as_array()
                .and_then(|a| a.first())
                .and_then(|v| v["version"].as_str())
                .unwrap_or("1.1.2");
            format!(
                "https://meta.fabricmc.net/v2/versions/loader/{}/{}/{}/server/jar",
                urlencoding::encode(&server.mc_version),
                urlencoding::encode(&lver),
                urlencoding::encode(iver)
            )
        }
    };

    let bytes = client
        .get(&url)
        .header("User-Agent", "TarnLauncher/1.2.0")
        .send()
        .await
        .map_err(|e| format!("Failed downloading server JAR: {}", e))?
        .error_for_status()
        .map_err(|e| format!("Server JAR HTTP error: {}", e))?
        .bytes()
        .await
        .map_err(|e| format!("Failed reading server JAR bytes: {}", e))?;

    fs::write(dest, &bytes).map_err(|e| format!("Failed writing server.jar: {}", e))?;
    Ok(())
}

fn write_server_properties(path: &PathBuf, server: &ServerProfile) -> Result<(), String> {
    let mut lines: Vec<String> = if path.exists() {
        fs::read_to_string(path)
            .unwrap_or_default()
            .lines()
            .map(String::from)
            .collect()
    } else {
        vec!["# Generated by Tarn".to_string()]
    };

    let updates = [
        ("server-port", server.port.to_string()),
        ("max-players", server.max_players.to_string()),
        ("motd", server.motd.clone()),
        ("online-mode", server.online_mode.to_string()),
    ];

    for (k, v) in updates {
        let prefix = format!("{}=", k);
        if let Some(slot) = lines.iter_mut().find(|l| l.starts_with(&prefix)) {
            *slot = format!("{}={}", k, v);
        } else {
            lines.push(format!("{}={}", k, v));
        }
    }

    fs::write(path, format!("{}\n", lines.join("\n")))
        .map_err(|e| format!("Failed writing server.properties: {}", e))
}

fn software_label(sw: &ServerSoftware) -> &'static str {
    match sw {
        ServerSoftware::Paper => "Paper",
        ServerSoftware::Fabric => "Fabric",
        ServerSoftware::Purpur => "Purpur",
    }
}

/* ---------- Playit.gg v2.x Public Tunnel Integration ---------- */

pub async fn start_playit_tunnel(
    app: AppHandle,
    client: Client,
    paths: LauncherPaths,
    playit_state: Arc<Mutex<Option<PlayitHandle>>>,
) -> Result<(), String> {
    {
        let guard = playit_state.lock().await;
        if guard.is_some() {
            return Err("playit.gg tunnel is already running".to_string());
        }
    }

    let bin_path = ensure_playit_binary(&app, &client, &paths).await?;

    let _ = app.emit(
        "playit-event",
        PlayitEvent {
            running: true,
            line: Some("[playit.gg] Starting tunnel agent (v2 standalone mode)...".to_string()),
            claim_url: None,
            public_address: None,
        },
    );

    // playit v2.1.0 runs cleanly in standalone window mode with just `--stdout`
    let mut cmd = Command::new(&bin_path);
    cmd.arg("--stdout")
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());

    #[cfg(target_os = "windows")]
    cmd.creation_flags(0x08000000);

    let mut child = cmd
        .spawn()
        .map_err(|e| format!("Failed starting playit.gg agent: {}", e))?;
    let pid = child.id().unwrap_or(0);

    {
        let mut guard = playit_state.lock().await;
        *guard = Some(PlayitHandle {
            pid,
            claim_url: None,
            public_address: None,
        });
    }

    let stdout = child.stdout.take();
    let stderr = child.stderr.take();

    if let Some(out) = stdout {
        let a = app.clone();
        let st = playit_state.clone();
        tokio::spawn(async move {
            let mut lines = BufReader::new(out).lines();
            while let Ok(Some(line)) = lines.next_line().await {
                handle_playit_line(&a, &st, &line).await;
            }
        });
    }

    if let Some(err) = stderr {
        let a = app.clone();
        let st = playit_state.clone();
        tokio::spawn(async move {
            let mut lines = BufReader::new(err).lines();
            while let Ok(Some(line)) = lines.next_line().await {
                handle_playit_line(&a, &st, &line).await;
            }
        });
    }

    let app_exit = app.clone();
    let st_exit = playit_state.clone();
    tokio::spawn(async move {
        let _ = child.wait().await;
        {
            let mut guard = st_exit.lock().await;
            *guard = None;
        }
        let _ = app_exit.emit(
            "playit-event",
            PlayitEvent {
                running: false,
                line: Some("[playit.gg] Tunnel stopped.".to_string()),
                claim_url: None,
                public_address: None,
            },
        );
    });

    Ok(())
}

pub async fn stop_playit_tunnel(
    playit_state: &Arc<Mutex<Option<PlayitHandle>>>,
) -> Result<(), String> {
    let pid = {
        let guard = playit_state.lock().await;
        guard.as_ref().map(|h| h.pid)
    };
    if let Some(pid) = pid {
        minecraft::kill_process(pid)?;
    }
    Ok(())
}

async fn handle_playit_line(
    app: &AppHandle,
    playit_state: &Arc<Mutex<Option<PlayitHandle>>>,
    raw_line: &str,
) {
    let clean = strip_ansi(raw_line);
    let trimmed = clean.trim();
    if trimmed.is_empty() {
        return;
    }

    let claim_url = extract_claim_url(trimmed);
    let public_address = extract_playit_address(trimmed);

    if claim_url.is_some() || public_address.is_some() {
        let mut guard = playit_state.lock().await;
        if let Some(ref mut h) = *guard {
            if claim_url.is_some() {
                h.claim_url = claim_url.clone();
            }
            if public_address.is_some() {
                h.public_address = public_address.clone();
            }
        }
    }

    let _ = app.emit(
        "playit-event",
        PlayitEvent {
            running: true,
            line: Some(trimmed.to_string()),
            claim_url,
            public_address,
        },
    );
}

async fn ensure_playit_binary(
    app: &AppHandle,
    client: &Client,
    paths: &LauncherPaths,
) -> Result<PathBuf, String> {
    let bin_name = if cfg!(target_os = "windows") {
        "playit.exe"
    } else {
        "playit"
    };
    let dest = paths.tools_dir.join(bin_name);
    if dest.exists() {
        return Ok(dest);
    }

    let _ = app.emit(
        "playit-event",
        PlayitEvent {
            running: true,
            line: Some("[playit.gg] Downloading official playit agent into tarn_data/tools/...".to_string()),
            claim_url: None,
            public_address: None,
        },
    );

    let rel: Value = client
        .get("https://api.github.com/repos/playit-cloud/playit-agent/releases/latest")
        .header("User-Agent", "TarnLauncher/1.2.0")
        .send()
        .await
        .map_err(|e| format!("Failed checking playit releases: {}", e))?
        .json()
        .await
        .map_err(|e| format!("Invalid playit release JSON: {}", e))?;

    let target_asset = if cfg!(target_os = "windows") {
        "playit-windows-x86_64-signed.exe"
    } else if cfg!(target_os = "macos") {
        "playit-macos-universal.tar.gz"
    } else if cfg!(target_arch = "aarch64") {
        "playit-linux-aarch64"
    } else {
        "playit-linux-amd64"
    };

    let url = rel
        .get("assets")
        .and_then(|a| a.as_array())
        .and_then(|arr| {
            arr.iter()
                .find(|x| x["name"].as_str() == Some(target_asset))
        })
        .and_then(|x| x["browser_download_url"].as_str())
        .ok_or_else(|| format!("Could not find {} in playit release", target_asset))?;

    let bytes = client
        .get(url)
        .header("User-Agent", "TarnLauncher/1.2.0")
        .send()
        .await
        .map_err(|e| format!("Failed downloading playit agent: {}", e))?
        .error_for_status()
        .map_err(|e| format!("playit download HTTP error: {}", e))?
        .bytes()
        .await
        .map_err(|e| format!("Failed reading playit bytes: {}", e))?;

    if target_asset.ends_with(".tar.gz") {
        let tar_path = paths.tools_dir.join(target_asset);
        fs::write(&tar_path, &bytes).map_err(|e| format!("Failed writing playit archive: {}", e))?;
        let status = std::process::Command::new("tar")
            .args(["-xzf"])
            .arg(&tar_path)
            .arg("-C")
            .arg(&paths.tools_dir)
            .status()
            .map_err(|e| format!("Failed extracting playit archive: {}", e))?;
        let _ = fs::remove_file(&tar_path);
        if !status.success() {
            return Err("Failed extracting playit-macos-universal.tar.gz".to_string());
        }
        // Locate binary if tar extracted into a subfolder
        if !dest.exists() {
            if let Some(found) = find_file_recursive(&paths.tools_dir, "playit") {
                let _ = fs::rename(&found, &dest);
            }
        }
    } else {
        fs::write(&dest, &bytes).map_err(|e| format!("Failed saving playit binary: {}", e))?;
    }

    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        if let Ok(meta) = fs::metadata(&dest) {
            let mut perms = meta.permissions();
            perms.set_mode(0o755);
            let _ = fs::set_permissions(&dest, perms);
        }
    }

    Ok(dest)
}

fn find_file_recursive(dir: &Path, filename: &str) -> Option<PathBuf> {
    if let Ok(entries) = fs::read_dir(dir) {
        for entry in entries.flatten() {
            let p = entry.path();
            if p.is_file() && p.file_name().and_then(|s| s.to_str()) == Some(filename) {
                return Some(p);
            }
            if p.is_dir() {
                if let Some(found) = find_file_recursive(&p, filename) {
                    return Some(found);
                }
            }
        }
    }
    None
}

fn extract_claim_url(line: &str) -> Option<String> {
    for tok in line.split_whitespace() {
        let clean = tok.trim_matches(|c: char| matches!(c, '(' | ')' | '[' | ']' | ',' | ';' | '"' | '\''));
        if clean.starts_with("https://playit.gg/claim/") {
            return Some(clean.to_string());
        }
    }
    None
}

fn extract_playit_address(line: &str) -> Option<String> {
    for tok in line.split_whitespace() {
        let clean = tok.trim_matches(|c: char| matches!(c, '(' | ')' | '[' | ']' | ',' | ';' | '"' | '\''));
        if (clean.contains(".joinmc.link")
            || clean.contains(".playit.gg")
            || clean.contains(".ply.gg"))
            && !clean.starts_with("http")
            && !clean.contains('/')
        {
            return Some(clean.to_string());
        }
    }
    None
}

fn strip_ansi(s: &str) -> String {
    let mut out = String::with_capacity(s.len());
    let mut chars = s.chars().peekable();
    while let Some(c) = chars.next() {
        if c == '\x1b' {
            if chars.peek() == Some(&'[') {
                chars.next();
                for ch in chars.by_ref() {
                    if ch.is_ascii_alphabetic() {
                        break;
                    }
                }
            }
        } else {
            out.push(c);
        }
    }
    out
}
