use crate::models::JavaInstallation;
use crate::storage::LauncherPaths;
use futures_util::StreamExt;
use reqwest::Client;
use serde_json::Value;
use std::collections::HashSet;
use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::process::Command;

#[cfg(target_os = "windows")]
use std::os::windows::process::CommandExt;

pub fn detect_java_installations(runtimes_dir: Option<&Path>) -> Vec<JavaInstallation> {
    let mut candidates: Vec<(PathBuf, bool)> = Vec::new();

    // 1. Portable runtimes managed inside tarn_data/runtimes/ (highest priority)
    if let Some(rdir) = runtimes_dir {
        scan_portable_runtimes(rdir, &mut candidates);
    }

    // 2. Environment & PATH
    if let Ok(java_home) = std::env::var("JAVA_HOME") {
        candidates.push((java_bin_from_home(Path::new(&java_home)), false));
    }
    if let Ok(path_var) = std::env::var("PATH") {
        let sep = if cfg!(target_os = "windows") { ';' } else { ':' };
        for dir in path_var.split(sep) {
            let p = Path::new(dir).join(java_exe_name());
            if p.exists() {
                candidates.push((p, false));
            }
        }
    }

    // 3. OS-standard JDK/JRE directories
    #[cfg(target_os = "windows")]
    {
        let roots = [
            PathBuf::from(r"C:\Program Files\Java"),
            PathBuf::from(r"C:\Program Files\Eclipse Adoptium"),
            PathBuf::from(r"C:\Program Files\Zulu"),
            PathBuf::from(r"C:\Program Files\Microsoft"),
            PathBuf::from(r"C:\Program Files\BellSoft"),
            PathBuf::from(r"C:\Program Files\Amazon Corretto"),
            PathBuf::from(r"C:\Program Files (x86)\Java"),
        ];
        for root in roots {
            scan_jdk_parent(&root, &mut candidates, false);
        }
        if let Some(local) = dirs::data_local_dir() {
            scan_jdk_parent(&local.join("Programs").join("Eclipse Adoptium"), &mut candidates, false);
        }
    }

    #[cfg(target_os = "macos")]
    {
        let roots = [
            PathBuf::from("/Library/Java/JavaVirtualMachines"),
            PathBuf::from("/opt/homebrew/opt"),
            PathBuf::from("/usr/local/opt"),
        ];
        for root in roots {
            scan_macos_jvms(&root, &mut candidates, false);
        }
        if let Some(home) = dirs::home_dir() {
            scan_macos_jvms(&home.join("Library/Java/JavaVirtualMachines"), &mut candidates, false);
        }
    }

    #[cfg(target_os = "linux")]
    {
        scan_jdk_parent(Path::new("/usr/lib/jvm"), &mut candidates, false);
        candidates.push((PathBuf::from("/usr/bin/java"), false));
    }

    let mut seen: HashSet<String> = HashSet::new();
    let mut results: Vec<JavaInstallation> = Vec::new();

    for (cand, portable) in candidates {
        if !cand.exists() {
            continue;
        }
        let canonical = cand.canonicalize().unwrap_or(cand);
        let key = canonical.to_string_lossy().to_string();
        let normalized_key = if cfg!(target_os = "windows") {
            key.to_lowercase()
        } else {
            key
        };
        if !seen.insert(normalized_key) {
            continue;
        }

        if let Some(info) = probe_java(&canonical, portable) {
            results.push(info);
        }
    }

    results.sort_by(|a, b| {
        b.major
            .cmp(&a.major)
            .then(b.portable.cmp(&a.portable))
            .then(a.path.cmp(&b.path))
    });
    results
}

pub fn probe_java(path: &Path, portable: bool) -> Option<JavaInstallation> {
    let mut cmd = Command::new(path);
    cmd.arg("-version");
    #[cfg(target_os = "windows")]
    cmd.creation_flags(0x08000000);

    let output = cmd.output().ok()?;
    let stderr = String::from_utf8_lossy(&output.stderr);
    let stdout = String::from_utf8_lossy(&output.stdout);
    let combined = format!("{}\n{}", stderr, stdout);

    let version = extract_quoted_version(&combined).unwrap_or_else(|| "unknown".to_string());
    let major = parse_major_version(&version);
    if major == 0 {
        return None;
    }

    let lower = combined.to_lowercase();
    let vendor = if lower.contains("temurin") || lower.contains("adoptium") {
        "Eclipse Temurin"
    } else if lower.contains("zulu") || lower.contains("azul") {
        "Azul Zulu"
    } else if lower.contains("microsoft") {
        "Microsoft OpenJDK"
    } else if lower.contains("corretto") {
        "Amazon Corretto"
    } else if lower.contains("graal") {
        "GraalVM"
    } else if lower.contains("openjdk") {
        "OpenJDK"
    } else {
        "Java"
    }
    .to_string();

    let clean_path = path
        .to_string_lossy()
        .trim_start_matches(r"\\?\")
        .to_string();

    Some(JavaInstallation {
        path: clean_path,
        version,
        major,
        vendor,
        portable,
    })
}

pub fn is_java_compatible(installed_major: u32, required_major: u32) -> bool {
    if required_major <= 8 {
        installed_major == 8
    } else {
        installed_major >= required_major
    }
}

pub fn pick_compatible_java(installs: &[JavaInstallation], required_major: u32) -> Option<JavaInstallation> {
    // 1. Exact major match (preferring portable if present)
    if let Some(exact) = installs.iter().find(|j| j.major == required_major) {
        return Some(exact.clone());
    }
    // 2. For modern MC (>=17), accept any newer major version (e.g., Java 25 for MC 1.21)
    if required_major > 8 {
        if let Some(newer) = installs
            .iter()
            .filter(|j| j.major > required_major)
            .min_by_key(|j| j.major)
        {
            return Some(newer.clone());
        }
    }
    None
}

pub fn recommended_java_major(mc_version: &str) -> u32 {
    let parts: Vec<u32> = mc_version
        .split('.')
        .filter_map(|p| p.split('-').next()?.parse::<u32>().ok())
        .collect();
    if parts.len() >= 2 {
        let (major, minor) = (parts[0], parts[1]);
        let patch = parts.get(2).copied().unwrap_or(0);
        if major >= 26 {
            return 25;
        }
        if major == 1 {
            if minor >= 21 || (minor == 20 && patch >= 5) {
                return 21;
            }
            if minor >= 17 {
                return 17;
            }
            return 8;
        }
    }
    21
}

/// Resolves a compatible Java executable, or downloads a portable Eclipse Temurin JRE into tarn_data/runtimes/.
pub async fn ensure_java_for_version<F>(
    client: &Client,
    paths: &LauncherPaths,
    required_major: u32,
    explicit_override: Option<&str>,
    auto_download: bool,
    mut on_progress: F,
) -> Result<String, String>
where
    F: FnMut(String, f32),
{
    // If the user explicitly configured a Java path, validate its version!
    if let Some(custom) = explicit_override.filter(|s| !s.trim().is_empty()) {
        let p = Path::new(custom);
        if let Some(info) = probe_java(p, false) {
            if is_java_compatible(info.major, required_major) {
                return Ok(info.path);
            }
            if !auto_download {
                return Err(format!(
                    "Selected Java ({}) is Java {}, but this Minecraft version requires Java {}. Enable Auto-Download Java in Settings or install Java {}.",
                    custom, info.major, required_major, required_major
                ));
            }
        }
    }

    // Check portable + system installations
    let installs = detect_java_installations(Some(&paths.runtimes_dir));
    if let Some(compat) = pick_compatible_java(&installs, required_major) {
        return Ok(compat.path);
    }

    if !auto_download {
        let found_desc = installs
            .first()
            .map(|j| format!("Java {}", j.major))
            .unwrap_or_else(|| "none".to_string());
        return Err(format!(
            "This Minecraft version requires Java {} (detected: {}). Enable Auto-Download Java in Settings or install Eclipse Temurin Java {}.",
            required_major, found_desc, required_major
        ));
    }

    // Download portable Eclipse Temurin JRE for required_major!
    download_portable_temurin(client, paths, required_major, &mut on_progress).await
}

async fn download_portable_temurin<F>(
    client: &Client,
    paths: &LauncherPaths,
    major: u32,
    on_progress: &mut F,
) -> Result<String, String>
where
    F: FnMut(String, f32),
{
    let os_name = if cfg!(target_os = "windows") {
        "windows"
    } else if cfg!(target_os = "macos") {
        "mac"
    } else {
        "linux"
    };
    let arch_name = if cfg!(target_arch = "aarch64") {
        "aarch64"
    } else {
        "x64"
    };

    on_progress(
        format!("Finding portable Temurin Java {} runtime...", major),
        6.0,
    );

    let api_url = format!(
        "https://api.adoptium.net/v3/assets/latest/{}/hotspot?os={}&architecture={}&image_type=jre",
        major, os_name, arch_name
    );

    let assets: Value = client
        .get(&api_url)
        .send()
        .await
        .map_err(|e| format!("Failed contacting Adoptium API for Java {}: {}", major, e))?
        .error_for_status()
        .map_err(|e| format!("Adoptium API returned error for Java {}: {}", major, e))?
        .json()
        .await
        .map_err(|e| format!("Invalid Adoptium response: {}", e))?;

    let pkg = assets
        .as_array()
        .and_then(|a| a.first())
        .and_then(|item| item.pointer("/binary/package"))
        .ok_or_else(|| format!("No portable Temurin Java {} JRE found for {}/{}", major, os_name, arch_name))?;

    let download_url = pkg["link"]
        .as_str()
        .ok_or_else(|| "Missing Java package download link".to_string())?;
    let archive_name = pkg["name"].as_str().unwrap_or("temurin-jre.archive");
    let total_size = pkg["size"].as_u64().unwrap_or(0);

    let target_dir = paths.runtimes_dir.join(format!("java-{}", major));
    if target_dir.exists() {
        let _ = fs::remove_dir_all(&target_dir);
    }
    fs::create_dir_all(&target_dir)
        .map_err(|e| format!("Failed creating runtime dir: {}", e))?;

    let archive_path = paths.runtimes_dir.join(archive_name);
    let resp = client
        .get(download_url)
        .send()
        .await
        .map_err(|e| format!("Failed downloading Java {}: {}", major, e))?
        .error_for_status()
        .map_err(|e| format!("Java {} download HTTP error: {}", major, e))?;

    let mut file = fs::File::create(&archive_path)
        .map_err(|e| format!("Failed creating temp archive: {}", e))?;
    let mut stream = resp.bytes_stream();
    let mut downloaded: u64 = 0;
    let mut last_pct: u32 = 0;

    while let Some(chunk) = stream.next().await {
        let bytes = chunk.map_err(|e| format!("Error reading Java {} stream: {}", major, e))?;
        file.write_all(&bytes)
            .map_err(|e| format!("Error writing Java archive: {}", e))?;
        downloaded += bytes.len() as u64;
        if total_size > 0 {
            let pct = ((downloaded as f64 / total_size as f64) * 100.0) as u32;
            if pct >= last_pct + 3 || pct == 100 {
                last_pct = pct;
                let bar_pct = 8.0 + (pct as f32 * 0.14);
                let mb_done = downloaded as f64 / (1024.0 * 1024.0);
                let mb_total = total_size as f64 / (1024.0 * 1024.0);
                on_progress(
                    format!("Downloading portable Java {} ({:.1} / {:.1} MB)...", major, mb_done, mb_total),
                    bar_pct,
                );
            }
        }
    }
    drop(file);

    on_progress(format!("Extracting portable Java {}...", major), 23.0);

    if archive_name.ends_with(".zip") {
        extract_zip(&archive_path, &target_dir)?;
    } else {
        // macOS / Linux .tar.gz extracted via native `tar`
        let status = Command::new("tar")
            .args(["-xzf"])
            .arg(&archive_path)
            .arg("-C")
            .arg(&target_dir)
            .status()
            .map_err(|e| format!("Failed running tar for Java {}: {}", major, e))?;
        if !status.success() {
            return Err(format!("tar extraction failed for Java {}", major));
        }
    }
    let _ = fs::remove_file(&archive_path);

    // Find extracted java executable
    let mut found = Vec::new();
    scan_portable_runtimes(&paths.runtimes_dir, &mut found);
    for (cand, _) in found {
        if let Some(info) = probe_java(&cand, true) {
            if is_java_compatible(info.major, major) {
                return Ok(info.path);
            }
        }
    }

    Err(format!(
        "Downloaded Java {} but could not locate the extracted java executable in {}",
        major,
        target_dir.display()
    ))
}

fn extract_zip(archive_path: &Path, dest_dir: &Path) -> Result<(), String> {
    let f = fs::File::open(archive_path)
        .map_err(|e| format!("Failed opening Java zip: {}", e))?;
    let mut zip = zip::ZipArchive::new(f)
        .map_err(|e| format!("Invalid Java zip archive: {}", e))?;
    for i in 0..zip.len() {
        let mut entry = zip.by_index(i).map_err(|e| e.to_string())?;
        let Some(rel) = entry.enclosed_name().map(|p| p.to_path_buf()) else {
            continue;
        };
        let out_path = dest_dir.join(rel);
        if entry.is_dir() {
            fs::create_dir_all(&out_path).ok();
        } else {
            if let Some(p) = out_path.parent() {
                fs::create_dir_all(p).ok();
            }
            let mut out = fs::File::create(&out_path)
                .map_err(|e| format!("Failed extracting {}: {}", out_path.display(), e))?;
            std::io::copy(&mut entry, &mut out)
                .map_err(|e| format!("Failed writing {}: {}", out_path.display(), e))?;
        }
    }
    Ok(())
}

fn java_exe_name() -> &'static str {
    if cfg!(target_os = "windows") {
        "java.exe"
    } else {
        "java"
    }
}

fn java_bin_from_home(home: &Path) -> PathBuf {
    home.join("bin").join(java_exe_name())
}

fn scan_portable_runtimes(runtimes_dir: &Path, out: &mut Vec<(PathBuf, bool)>) {
    if let Ok(entries) = fs::read_dir(runtimes_dir) {
        for entry in entries.flatten() {
            let p = entry.path();
            if !p.is_dir() {
                continue;
            }
            // Direct or one nested top-level folder (e.g. runtimes/java-25/jdk-25.0.5+1-jre/bin/java.exe)
            let direct = java_bin_from_home(&p);
            if direct.exists() {
                out.push((direct, true));
            }
            if let Ok(sub_entries) = fs::read_dir(&p) {
                for sub in sub_entries.flatten() {
                    let sp = sub.path();
                    if sp.is_dir() {
                        let b1 = java_bin_from_home(&sp);
                        if b1.exists() {
                            out.push((b1, true));
                        }
                        let b_mac = sp.join("Contents/Home/bin/java");
                        if b_mac.exists() {
                            out.push((b_mac, true));
                        }
                    }
                }
            }
        }
    }
}

fn scan_jdk_parent(parent: &Path, out: &mut Vec<(PathBuf, bool)>, portable: bool) {
    if let Ok(entries) = fs::read_dir(parent) {
        for entry in entries.flatten() {
            let p = entry.path();
            if p.is_dir() {
                let bin = java_bin_from_home(&p);
                if bin.exists() {
                    out.push((bin, portable));
                }
            }
        }
    }
}

#[cfg(target_os = "macos")]
fn scan_macos_jvms(parent: &Path, out: &mut Vec<(PathBuf, bool)>, portable: bool) {
    if let Ok(entries) = fs::read_dir(parent) {
        for entry in entries.flatten() {
            let p = entry.path();
            if p.is_dir() {
                let mac_bin = p.join("Contents/Home/bin/java");
                if mac_bin.exists() {
                    out.push((mac_bin, portable));
                }
                let direct = p.join("bin/java");
                if direct.exists() {
                    out.push((direct, portable));
                }
            }
        }
    }
}

fn extract_quoted_version(text: &str) -> Option<String> {
    let start = text.find('"')? + 1;
    let rest = &text[start..];
    let end = rest.find('"')?;
    Some(rest[..end].to_string())
}

fn parse_major_version(ver: &str) -> u32 {
    let mut parts = ver.split('.');
    let first = parts
        .next()
        .and_then(|s| s.split(&['-', '_', '+'][..]).next())
        .and_then(|s| s.parse::<u32>().ok())
        .unwrap_or(0);
    if first == 1 {
        parts
            .next()
            .and_then(|s| s.parse::<u32>().ok())
            .unwrap_or(8)
    } else {
        first
    }
}
