use crate::accounts;
use crate::java;
use crate::loaders;
use crate::models::{
    Account, AccountKind, GameExitEvent, GameLogEvent, Instance, LaunchProgressEvent,
    LauncherSettings, MinecraftVersionSummary,
};
use crate::storage::LauncherPaths;
use futures_util::stream::{self, StreamExt};
use reqwest::Client;
use serde_json::Value;
use sha1::{Digest, Sha1};
use std::collections::{HashMap, HashSet};
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Stdio;
use std::sync::Arc;
use std::time::Instant;
use tauri::{AppHandle, Emitter};
use tokio::io::{AsyncBufReadExt, BufReader};
use tokio::process::Command;
use tokio::sync::Mutex;

const VERSION_MANIFEST_URL: &str = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";

#[derive(Debug, Clone)]
struct DownloadTask {
    url: String,
    dest: PathBuf,
    sha1: Option<String>,
}

pub async fn fetch_minecraft_versions(
    client: &Client,
    paths: &LauncherPaths,
    include_snapshots: bool,
) -> Result<Vec<MinecraftVersionSummary>, String> {
    let manifest = load_or_fetch_manifest(client, paths).await?;
    let mut out = Vec::new();
    if let Some(versions) = manifest.get("versions").and_then(|v| v.as_array()) {
        for v in versions {
            let vtype = v.get("type").and_then(|x| x.as_str()).unwrap_or("");
            if !include_snapshots && vtype != "release" {
                continue;
            }
            if let Some(id) = v.get("id").and_then(|x| x.as_str()) {
                out.push(MinecraftVersionSummary {
                    id: id.to_string(),
                    r#type: vtype.to_string(),
                    release_time: v
                        .get("releaseTime")
                        .and_then(|x| x.as_str())
                        .unwrap_or("")
                        .to_string(),
                });
            }
        }
    }
    Ok(out)
}

async fn load_or_fetch_manifest(client: &Client, paths: &LauncherPaths) -> Result<Value, String> {
    let cache = paths.meta_dir.join("version_manifest_v2.json");
    match client.get(VERSION_MANIFEST_URL).send().await {
        Ok(resp) if resp.status().is_success() => {
            if let Ok(text) = resp.text().await {
                if let Ok(json) = serde_json::from_str::<Value>(&text) {
                    fs::write(&cache, &text).ok();
                    return Ok(json);
                }
            }
        }
        _ => {}
    }
    if cache.exists() {
        let text = fs::read_to_string(&cache)
            .map_err(|e| format!("Offline and failed reading cached manifest: {}", e))?;
        return serde_json::from_str(&text)
            .map_err(|e| format!("Cached manifest corrupted: {}", e));
    }
    Err("Failed to fetch Minecraft version manifest (check internet connection)".to_string())
}

async fn load_or_fetch_version_json(
    client: &Client,
    paths: &LauncherPaths,
    mc_version: &str,
) -> Result<Value, String> {
    let local = paths
        .versions_dir
        .join(mc_version)
        .join(format!("{}.json", mc_version));
    if local.exists() {
        let text = fs::read_to_string(&local)
            .map_err(|e| format!("Failed reading cached version JSON: {}", e))?;
        if let Ok(v) = serde_json::from_str::<Value>(&text) {
            return Ok(v);
        }
    }

    let manifest = load_or_fetch_manifest(client, paths).await?;
    let url = manifest
        .get("versions")
        .and_then(|v| v.as_array())
        .and_then(|arr| {
            arr.iter()
                .find(|v| v.get("id").and_then(|i| i.as_str()) == Some(mc_version))
        })
        .and_then(|v| v.get("url").and_then(|u| u.as_str()))
        .ok_or_else(|| format!("Minecraft version {} not found in manifest", mc_version))?;

    let text = client
        .get(url)
        .send()
        .await
        .map_err(|e| format!("Failed fetching version JSON: {}", e))?
        .text()
        .await
        .map_err(|e| format!("Failed reading version JSON body: {}", e))?;

    let json: Value =
        serde_json::from_str(&text).map_err(|e| format!("Invalid version JSON: {}", e))?;
    if let Some(parent) = local.parent() {
        fs::create_dir_all(parent).ok();
    }
    fs::write(&local, &text).ok();
    Ok(json)
}

fn emit_progress(app: &AppHandle, instance_id: &str, stage: &str, message: &str, percent: f32) {
    let _ = app.emit(
        "launch-progress",
        LaunchProgressEvent {
            instance_id: instance_id.to_string(),
            stage: stage.to_string(),
            message: message.to_string(),
            percent,
        },
    );
}

pub async fn launch_instance(
    app: AppHandle,
    client: Client,
    paths: LauncherPaths,
    instance: Instance,
    account: Account,
    settings: LauncherSettings,
    running_pids: Arc<Mutex<HashMap<String, u32>>>,
    on_exit_update: Arc<dyn Fn(String, u64) + Send + Sync>,
) -> Result<u32, String> {
    let iid = instance.id.clone();

    emit_progress(&app, &iid, "prepare", "Preparing instance...", 3.0);
    let mc_dir = paths.ensure_instance_dirs(&iid)?;
    let natives_dir = paths.instance_natives_dir(&iid);

    // 1. Fetch Vanilla version JSON FIRST so we know the exact required Java version!
    emit_progress(
        &app,
        &iid,
        "manifest",
        &format!("Loading Minecraft {} metadata...", instance.mc_version),
        5.0,
    );
    let vanilla_json = load_or_fetch_version_json(&client, &paths, &instance.mc_version).await?;

    let required_java = vanilla_json
        .pointer("/javaVersion/majorVersion")
        .and_then(|v| v.as_u64())
        .map(|v| v as u32)
        .unwrap_or_else(|| java::recommended_java_major(&instance.mc_version));

    // 2. Resolve compatible Java runtime — or auto-download portable Temurin JRE!
    let explicit_java = instance
        .java_path
        .as_deref()
        .filter(|s| !s.trim().is_empty())
        .or_else(|| settings.default_java_path.as_deref().filter(|s| !s.trim().is_empty()));

    let app_j = app.clone();
    let iid_j = iid.clone();
    let java_path = java::ensure_java_for_version(
        &client,
        &paths,
        required_java,
        explicit_java,
        settings.auto_download_java,
        move |msg, pct| {
            emit_progress(&app_j, &iid_j, "java", &msg, pct);
        },
    )
    .await?;

    // 3. Resolve Mod Loader profile if needed
    emit_progress(&app, &iid, "loader", "Resolving mod loader profile...", 26.0);
    let loader_json = loaders::resolve_loader_profile(
        &client,
        &paths,
        &java_path,
        &instance.loader,
        &instance.mc_version,
        instance.loader_version.as_deref(),
    )
    .await?;

    // 4. Download client JAR
    let client_jar_path = paths
        .versions_dir
        .join(&instance.mc_version)
        .join(format!("{}.jar", instance.mc_version));
    let mut download_tasks: Vec<DownloadTask> = Vec::new();
    if let Some(dl) = vanilla_json.pointer("/downloads/client") {
        if let Some(url) = dl.get("url").and_then(|u| u.as_str()) {
            let sha1 = dl.get("sha1").and_then(|s| s.as_str()).map(String::from);
            if !file_valid(&client_jar_path, sha1.as_deref()) {
                download_tasks.push(DownloadTask {
                    url: url.to_string(),
                    dest: client_jar_path.clone(),
                    sha1,
                });
            }
        }
    }

    // 5. Collect libraries (loader overrides take precedence in classpath)
    let mut classpath_entries: Vec<PathBuf> = Vec::new();
    let mut seen_artifacts: HashSet<String> = HashSet::new();
    let mut native_jars_to_extract: Vec<(PathBuf, Vec<String>)> = Vec::new();

    let mut lib_sources: Vec<&Value> = Vec::new();
    if let Some(ref lj) = loader_json {
        if let Some(arr) = lj.get("libraries").and_then(|l| l.as_array()) {
            lib_sources.extend(arr.iter());
        }
    }
    if let Some(arr) = vanilla_json.get("libraries").and_then(|l| l.as_array()) {
        lib_sources.extend(arr.iter());
    }

    for lib in lib_sources {
        if !rules_allow(lib.get("rules")) {
            continue;
        }
        let name = lib.get("name").and_then(|n| n.as_str()).unwrap_or("");
        let dedup_key = maven_dedup_key(name);

        if let Some(art) = lib.pointer("/downloads/artifact") {
            if let (Some(path_str), Some(url)) = (
                art.get("path").and_then(|p| p.as_str()),
                art.get("url").and_then(|u| u.as_str()),
            ) {
                if !url.is_empty() {
                    let dest = paths.libraries_dir.join(path_str);
                    let sha1 = art.get("sha1").and_then(|s| s.as_str()).map(String::from);
                    if !file_valid(&dest, sha1.as_deref()) {
                        download_tasks.push(DownloadTask {
                            url: url.to_string(),
                            dest: dest.clone(),
                            sha1,
                        });
                    }
                    if dedup_key.is_empty() || seen_artifacts.insert(dedup_key.clone()) {
                        classpath_entries.push(dest);
                    }
                }
            }
        } else if !name.is_empty() {
            if let Some(rel_path) = maven_name_to_path(name) {
                let dest = paths.libraries_dir.join(&rel_path);
                let base_url = lib
                    .get("url")
                    .and_then(|u| u.as_str())
                    .unwrap_or("https://libraries.minecraft.net/");
                let url = format!("{}/{}", base_url.trim_end_matches('/'), rel_path);
                let sha1 = lib.get("sha1").and_then(|s| s.as_str()).map(String::from);
                if !file_valid(&dest, sha1.as_deref()) {
                    download_tasks.push(DownloadTask {
                        url,
                        dest: dest.clone(),
                        sha1,
                    });
                }
                if dedup_key.is_empty() || seen_artifacts.insert(dedup_key.clone()) {
                    classpath_entries.push(dest);
                }
            }
        }

        if let Some(natives_map) = lib.get("natives").and_then(|n| n.as_object()) {
            let os_key = current_mojang_os();
            if let Some(classifier_tmpl) = natives_map.get(os_key).and_then(|v| v.as_str()) {
                let arch_bits = if cfg!(target_pointer_width = "64") {
                    "64"
                } else {
                    "32"
                };
                let classifier = classifier_tmpl.replace("${arch}", arch_bits);
                if let Some(cls) = lib.pointer(&format!("/downloads/classifiers/{}", classifier)) {
                    if let (Some(path_str), Some(url)) = (
                        cls.get("path").and_then(|p| p.as_str()),
                        cls.get("url").and_then(|u| u.as_str()),
                    ) {
                        let dest = paths.libraries_dir.join(path_str);
                        let sha1 = cls.get("sha1").and_then(|s| s.as_str()).map(String::from);
                        if !file_valid(&dest, sha1.as_deref()) {
                            download_tasks.push(DownloadTask {
                                url: url.to_string(),
                                dest: dest.clone(),
                                sha1,
                            });
                        }
                        let excludes: Vec<String> = lib
                            .pointer("/extract/exclude")
                            .and_then(|e| e.as_array())
                            .map(|a| {
                                a.iter()
                                    .filter_map(|v| v.as_str().map(String::from))
                                    .collect()
                            })
                            .unwrap_or_default();
                        native_jars_to_extract.push((dest, excludes));
                    }
                }
            }
        }
    }

    classpath_entries.push(client_jar_path.clone());

    // 6. Asset index + assets
    emit_progress(&app, &iid, "assets", "Verifying Minecraft assets...", 30.0);
    let asset_index_id = vanilla_json
        .pointer("/assetIndex/id")
        .and_then(|v| v.as_str())
        .or_else(|| vanilla_json.get("assets").and_then(|v| v.as_str()))
        .unwrap_or("legacy")
        .to_string();

    if let Some(ai) = vanilla_json.get("assetIndex") {
        let ai_url = ai.get("url").and_then(|v| v.as_str()).unwrap_or("");
        let ai_path = paths
            .assets_dir
            .join("indexes")
            .join(format!("{}.json", asset_index_id));
        if !ai_path.exists() && !ai_url.is_empty() {
            if let Some(p) = ai_path.parent() {
                fs::create_dir_all(p).ok();
            }
            let text = client
                .get(ai_url)
                .send()
                .await
                .map_err(|e| format!("Failed downloading asset index: {}", e))?
                .text()
                .await
                .map_err(|e| format!("Failed reading asset index: {}", e))?;
            fs::write(&ai_path, &text).ok();
        }
        if ai_path.exists() {
            if let Ok(raw) = fs::read_to_string(&ai_path) {
                if let Ok(idx_json) = serde_json::from_str::<Value>(&raw) {
                    if let Some(objs) = idx_json.get("objects").and_then(|o| o.as_object()) {
                        for obj in objs.values() {
                            if let Some(hash) = obj.get("hash").and_then(|h| h.as_str()) {
                                if hash.len() >= 2 {
                                    let prefix = &hash[..2];
                                    let dest = paths
                                        .assets_dir
                                        .join("objects")
                                        .join(prefix)
                                        .join(hash);
                                    if !dest.exists() {
                                        download_tasks.push(DownloadTask {
                                            url: format!(
                                                "https://resources.download.minecraft.net/{}/{}",
                                                prefix, hash
                                            ),
                                            dest,
                                            sha1: Some(hash.to_string()),
                                        });
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // 7. Concurrent SHA-1 verified downloads
    let total = download_tasks.len();
    if total > 0 {
        emit_progress(
            &app,
            &iid,
            "downloading",
            &format!("Downloading {} game files...", total),
            34.0,
        );
        let done_counter = Arc::new(std::sync::atomic::AtomicUsize::new(0));
        let app_clone = app.clone();
        let iid_clone = iid.clone();
        let client_clone = client.clone();

        let results: Vec<Result<(), String>> = stream::iter(download_tasks)
            .map(|task| {
                let c = client_clone.clone();
                let dc = done_counter.clone();
                let a = app_clone.clone();
                let id = iid_clone.clone();
                async move {
                    download_file(&c, &task).await?;
                    let finished = dc.fetch_add(1, std::sync::atomic::Ordering::Relaxed) + 1;
                    if finished % 15 == 0 || finished == total {
                        let pct = 34.0 + (finished as f32 / total as f32) * 52.0;
                        emit_progress(
                            &a,
                            &id,
                            "downloading",
                            &format!("Downloaded {}/{} files", finished, total),
                            pct,
                        );
                    }
                    Ok(())
                }
            })
            .buffer_unordered(12)
            .collect()
            .await;

        for r in results {
            r?;
        }
    }

    // 8. Extract legacy natives
    if !native_jars_to_extract.is_empty() {
        emit_progress(&app, &iid, "natives", "Extracting native libraries...", 88.0);
        for (jar_path, excludes) in &native_jars_to_extract {
            if jar_path.exists() {
                extract_natives(jar_path, &natives_dir, excludes)?;
            }
        }
    }

    // 9. Authlib-injector for Ely.by / Custom Authlib
    let mut authlib_agent_arg: Option<String> = None;
    if matches!(account.kind, AccountKind::ElyBy | AccountKind::Authlib) {
        emit_progress(&app, &iid, "auth", "Preparing authlib-injector...", 91.0);
        let jar = accounts::ensure_authlib_injector(&client, &paths).await?;
        let server_url = match account.kind {
            AccountKind::ElyBy => "https://authserver.ely.by/api/authlib-injector".to_string(),
            AccountKind::Authlib => account
                .auth_server_url
                .clone()
                .unwrap_or_else(|| "https://authserver.ely.by/api/authlib-injector".to_string()),
            _ => String::new(),
        };
        authlib_agent_arg = Some(format!("-javaagent:{}={}", jar.display(), server_url));
    }

    // 10. Assemble JVM + Game arguments
    emit_progress(
        &app,
        &iid,
        "launching",
        &format!("Launching with Java {}...", required_java),
        95.0,
    );
    let main_class = loader_json
        .as_ref()
        .and_then(|j| j.get("mainClass").and_then(|v| v.as_str()))
        .or_else(|| vanilla_json.get("mainClass").and_then(|v| v.as_str()))
        .ok_or_else(|| "Missing mainClass in version profile".to_string())?
        .to_string();

    let cp_sep = if cfg!(target_os = "windows") { ";" } else { ":" };
    let classpath_str = classpath_entries
        .iter()
        .map(|p| p.to_string_lossy().to_string())
        .collect::<Vec<_>>()
        .join(cp_sep);

    let memory_mb = instance.memory_mb.unwrap_or(settings.default_memory_mb).max(512);
    let min_mem = (memory_mb / 2).clamp(512, 2048);

    let mut vars: HashMap<&str, String> = HashMap::new();
    vars.insert("auth_player_name", account.username.clone());
    vars.insert("version_name", instance.mc_version.clone());
    vars.insert("game_directory", mc_dir.to_string_lossy().to_string());
    vars.insert("assets_root", paths.assets_dir.to_string_lossy().to_string());
    vars.insert("assets_index_name", asset_index_id);
    vars.insert("auth_uuid", account.uuid.replace('-', ""));
    vars.insert(
        "auth_access_token",
        account
            .access_token
            .clone()
            .unwrap_or_else(|| "0".to_string()),
    );
    vars.insert("clientid", "Tarn".to_string());
    vars.insert("auth_xuid", "0".to_string());
    vars.insert(
        "user_type",
        match account.kind {
            AccountKind::Microsoft => "msa".to_string(),
            _ => "mojang".to_string(),
        },
    );
    vars.insert("user_properties", "{}".to_string());
    vars.insert(
        "version_type",
        vanilla_json
            .get("type")
            .and_then(|v| v.as_str())
            .unwrap_or("release")
            .to_string(),
    );
    vars.insert("natives_directory", natives_dir.to_string_lossy().to_string());
    vars.insert("launcher_name", "Tarn".to_string());
    vars.insert("launcher_version", "1.0.0".to_string());
    vars.insert("classpath", classpath_str);
    vars.insert("classpath_separator", cp_sep.to_string());
    vars.insert(
        "library_directory",
        paths.libraries_dir.to_string_lossy().to_string(),
    );

    let mut jvm_args: Vec<String> = Vec::new();

    #[cfg(target_os = "macos")]
    jvm_args.push("-XstartOnFirstThread".to_string());

    jvm_args.push(format!("-Xms{}M", min_mem));
    jvm_args.push(format!("-Xmx{}M", memory_mb));

    let extra_jvm = instance
        .jvm_args
        .as_deref()
        .filter(|s| !s.trim().is_empty())
        .unwrap_or(settings.default_jvm_args.as_str());
    for token in extra_jvm.split_whitespace() {
        jvm_args.push(token.to_string());
    }

    if let Some(agent) = authlib_agent_arg {
        jvm_args.push(agent);
        if settings.hide_authlib_server_name {
            jvm_args.push("-Dauthlibinjector.noShowServerName".to_string());
        }
    }

    let mut profile_jvm = collect_args(vanilla_json.pointer("/arguments/jvm"), &vars);
    if let Some(ref lj) = loader_json {
        profile_jvm.extend(collect_args(lj.pointer("/arguments/jvm"), &vars));
    }
    if profile_jvm.is_empty() {
        profile_jvm.push(format!("-Djava.library.path={}", natives_dir.display()));
        profile_jvm.push("-cp".to_string());
        profile_jvm.push(vars["classpath"].clone());
    } else if !profile_jvm.iter().any(|a| a == "-cp" || a == "-classpath") {
        profile_jvm.push("-cp".to_string());
        profile_jvm.push(vars["classpath"].clone());
    }
    jvm_args.extend(profile_jvm);

    let mut game_args: Vec<String> = Vec::new();
    if let Some(modern) = vanilla_json.pointer("/arguments/game") {
        game_args.extend(collect_args(Some(modern), &vars));
    } else if let Some(legacy) = vanilla_json.get("minecraftArguments").and_then(|v| v.as_str()) {
        for tok in legacy.split_whitespace() {
            game_args.push(substitute_vars(tok, &vars));
        }
    }
    if let Some(ref lj) = loader_json {
        if let Some(modern) = lj.pointer("/arguments/game") {
            game_args.extend(collect_args(Some(modern), &vars));
        }
    }

    // 11. Spawn Minecraft process
    let mut cmd = Command::new(&java_path);
    cmd.current_dir(&mc_dir)
        .args(&jvm_args)
        .arg(&main_class)
        .args(&game_args)
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());

    #[cfg(target_os = "windows")]
    cmd.creation_flags(0x08000000);

    let mut child = cmd
        .spawn()
        .map_err(|e| format!("Failed launching Java ({}): {}", java_path, e))?;

    let pid = child.id().unwrap_or(0);
    {
        let mut map = running_pids.lock().await;
        map.insert(iid.clone(), pid);
    }

    emit_progress(&app, &iid, "running", "Minecraft is running", 100.0);

    let stdout = child.stdout.take();
    let stderr = child.stderr.take();

    if let Some(out) = stdout {
        let app_o = app.clone();
        let iid_o = iid.clone();
        tokio::spawn(async move {
            let mut lines = BufReader::new(out).lines();
            while let Ok(Some(line)) = lines.next_line().await {
                let _ = app_o.emit(
                    "game-log",
                    GameLogEvent {
                        instance_id: iid_o.clone(),
                        stream: "stdout".to_string(),
                        line,
                    },
                );
            }
        });
    }

    if let Some(err) = stderr {
        let app_e = app.clone();
        let iid_e = iid.clone();
        tokio::spawn(async move {
            let mut lines = BufReader::new(err).lines();
            while let Ok(Some(line)) = lines.next_line().await {
                let _ = app_e.emit(
                    "game-log",
                    GameLogEvent {
                        instance_id: iid_e.clone(),
                        stream: "stderr".to_string(),
                        line,
                    },
                );
            }
        });
    }

    let started = Instant::now();
    let app_exit = app.clone();
    let iid_exit = iid.clone();
    let running_clone = running_pids.clone();

    tokio::spawn(async move {
        let status = child.wait().await.ok();
        let code = status.and_then(|s| s.code());
        let elapsed = started.elapsed().as_secs();
        {
            let mut map = running_clone.lock().await;
            map.remove(&iid_exit);
        }
        on_exit_update(iid_exit.clone(), elapsed);
        let _ = app_exit.emit(
            "game-exit",
            GameExitEvent {
                instance_id: iid_exit,
                exit_code: code,
                playtime_added_secs: elapsed,
            },
        );
    });

    Ok(pid)
}

pub fn kill_process(pid: u32) -> Result<(), String> {
    if pid == 0 {
        return Ok(());
    }
    #[cfg(target_os = "windows")]
    {
        use std::os::windows::process::CommandExt;
        let mut cmd = std::process::Command::new("taskkill");
        cmd.args(["/PID", &pid.to_string(), "/F", "/T"])
            .creation_flags(0x08000000);
        let _ = cmd.output();
    }
    #[cfg(not(target_os = "windows"))]
    {
        let _ = std::process::Command::new("kill")
            .args(["-9", &pid.to_string()])
            .output();
    }
    Ok(())
}

async fn download_file(client: &Client, task: &DownloadTask) -> Result<(), String> {
    if let Some(parent) = task.dest.parent() {
        fs::create_dir_all(parent)
            .map_err(|e| format!("Failed creating dir {}: {}", parent.display(), e))?;
    }
    let resp = client
        .get(&task.url)
        .send()
        .await
        .map_err(|e| format!("Download failed {}: {}", task.url, e))?
        .error_for_status()
        .map_err(|e| format!("HTTP error {}: {}", task.url, e))?;

    let bytes = resp
        .bytes()
        .await
        .map_err(|e| format!("Failed reading bytes {}: {}", task.url, e))?;

    if let Some(ref expected) = task.sha1 {
        let mut hasher = Sha1::new();
        hasher.update(&bytes);
        let actual = hex::encode(hasher.finalize());
        if !actual.eq_ignore_ascii_case(expected) {
            return Err(format!(
                "SHA-1 mismatch for {} (expected {}, got {})",
                task.url, expected, actual
            ));
        }
    }

    let tmp = task.dest.with_extension("part");
    fs::write(&tmp, &bytes).map_err(|e| format!("Failed writing {}: {}", tmp.display(), e))?;
    fs::rename(&tmp, &task.dest)
        .map_err(|e| format!("Failed renaming {}: {}", task.dest.display(), e))?;
    Ok(())
}

fn file_valid(path: &Path, expected_sha1: Option<&str>) -> bool {
    if !path.exists() {
        return false;
    }
    let Some(expected) = expected_sha1 else {
        return true;
    };
    let Ok(bytes) = fs::read(path) else {
        return false;
    };
    let mut hasher = Sha1::new();
    hasher.update(&bytes);
    hex::encode(hasher.finalize()).eq_ignore_ascii_case(expected)
}

fn extract_natives(jar_path: &Path, dest_dir: &Path, excludes: &[String]) -> Result<(), String> {
    let file = fs::File::open(jar_path)
        .map_err(|e| format!("Failed opening native JAR {}: {}", jar_path.display(), e))?;
    let mut archive = zip::ZipArchive::new(file)
        .map_err(|e| format!("Invalid zip {}: {}", jar_path.display(), e))?;

    for i in 0..archive.len() {
        let mut entry = archive.by_index(i).map_err(|e| e.to_string())?;
        let name = entry.name().to_string();
        if entry.is_dir()
            || name.starts_with("META-INF/")
            || excludes.iter().any(|ex| name.starts_with(ex))
        {
            continue;
        }
        let out_path = dest_dir.join(&name);
        if let Some(p) = out_path.parent() {
            fs::create_dir_all(p).ok();
        }
        let mut outfile = fs::File::create(&out_path)
            .map_err(|e| format!("Failed creating native {}: {}", out_path.display(), e))?;
        std::io::copy(&mut entry, &mut outfile)
            .map_err(|e| format!("Failed extracting native {}: {}", name, e))?;
    }
    Ok(())
}

fn current_mojang_os() -> &'static str {
    if cfg!(target_os = "windows") {
        "windows"
    } else if cfg!(target_os = "macos") {
        "osx"
    } else {
        "linux"
    }
}

fn current_arch_matches(arch: &str) -> bool {
    match arch {
        "x86" => cfg!(target_arch = "x86"),
        "x86_64" | "amd64" => cfg!(target_arch = "x86_64"),
        "arm64" | "aarch64" => cfg!(target_arch = "aarch64"),
        _ => true,
    }
}

fn rules_allow(rules: Option<&Value>) -> bool {
    let Some(arr) = rules.and_then(|r| r.as_array()) else {
        return true;
    };
    if arr.is_empty() {
        return true;
    }

    let mut allowed = false;
    for rule in arr {
        let action = rule.get("action").and_then(|a| a.as_str()).unwrap_or("allow");
        if rule.get("features").is_some() {
            continue;
        }

        let mut matches = true;
        if let Some(os) = rule.get("os").and_then(|o| o.as_object()) {
            if let Some(name) = os.get("name").and_then(|n| n.as_str()) {
                if name != current_mojang_os() {
                    matches = false;
                }
            }
            if let Some(arch) = os.get("arch").and_then(|a| a.as_str()) {
                if !current_arch_matches(arch) {
                    matches = false;
                }
            }
        }
        if matches {
            allowed = action == "allow";
        }
    }
    allowed
}

fn collect_args(node: Option<&Value>, vars: &HashMap<&str, String>) -> Vec<String> {
    let mut out = Vec::new();
    let Some(arr) = node.and_then(|v| v.as_array()) else {
        return out;
    };
    for item in arr {
        if let Some(s) = item.as_str() {
            out.push(substitute_vars(s, vars));
        } else if let Some(obj) = item.as_object() {
            if !rules_allow(obj.get("rules")) {
                continue;
            }
            if let Some(val) = obj.get("value") {
                if let Some(s) = val.as_str() {
                    out.push(substitute_vars(s, vars));
                } else if let Some(list) = val.as_array() {
                    for s in list.iter().filter_map(|x| x.as_str()) {
                        out.push(substitute_vars(s, vars));
                    }
                }
            }
        }
    }
    out
}

fn substitute_vars(input: &str, vars: &HashMap<&str, String>) -> String {
    let mut s = input.to_string();
    for (k, v) in vars {
        let needle = format!("${{{}}}", k);
        if s.contains(&needle) {
            s = s.replace(&needle, v);
        }
    }
    s
}

fn maven_name_to_path(name: &str) -> Option<String> {
    let (coords, ext) = match name.split_once('@') {
        Some((c, e)) => (c, e),
        None => (name, "jar"),
    };
    let parts: Vec<&str> = coords.split(':').collect();
    if parts.len() < 3 {
        return None;
    }
    let group_path = parts[0].replace('.', "/");
    let artifact = parts[1];
    let version = parts[2];
    let filename = if parts.len() >= 4 {
        format!("{}-{}-{}.{}", artifact, version, parts[3], ext)
    } else {
        format!("{}-{}.{}", artifact, version, ext)
    };
    Some(format!("{}/{}/{}/{}", group_path, artifact, version, filename))
}

fn maven_dedup_key(name: &str) -> String {
    let coords = name.split('@').next().unwrap_or(name);
    let parts: Vec<&str> = coords.split(':').collect();
    if parts.len() >= 4 {
        format!("{}:{}:{}", parts[0], parts[1], parts[3])
    } else if parts.len() >= 2 {
        format!("{}:{}", parts[0], parts[1])
    } else {
        String::new()
    }
}
