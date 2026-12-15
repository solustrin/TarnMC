use crate::models::{AppStateData, CustomFontEntry};
use base64::Engine;
use std::fs;
use std::path::{Path, PathBuf};

#[derive(Debug, Clone)]
pub struct LauncherPaths {
    pub root: PathBuf,
    pub is_portable: bool,
    pub state_file: PathBuf,
    pub meta_dir: PathBuf,
    pub assets_dir: PathBuf,
    pub libraries_dir: PathBuf,
    pub versions_dir: PathBuf,
    pub runtimes_dir: PathBuf,
    pub instances_dir: PathBuf,
    pub mod_library_dir: PathBuf,
    pub servers_dir: PathBuf,
    pub tools_dir: PathBuf,
    pub fonts_dir: PathBuf,
    pub media_dir: PathBuf,
    pub authlib_dir: PathBuf,
}

impl LauncherPaths {
    pub fn init() -> Result<Self, String> {
        let portable_candidate = resolve_portable_root();
        let (root, is_portable) = if let Some(cand) = portable_candidate {
            if ensure_writable_dir(&cand) {
                (cand, true)
            } else {
                let fallback = dirs::data_dir()
                    .or_else(dirs::home_dir)
                    .ok_or_else(|| "Unable to determine data directory".to_string())?
                    .join("Tarn");
                (fallback, false)
            }
        } else {
            let fallback = dirs::data_dir()
                .or_else(dirs::home_dir)
                .ok_or_else(|| "Unable to determine data directory".to_string())?
                .join("Tarn");
            (fallback, false)
        };

        let paths = Self {
            state_file: root.join("config.json"),
            meta_dir: root.join("meta"),
            assets_dir: root.join("assets"),
            libraries_dir: root.join("libraries"),
            versions_dir: root.join("versions"),
            runtimes_dir: root.join("runtimes"),
            instances_dir: root.join("instances"),
            mod_library_dir: root.join("mod_library"),
            servers_dir: root.join("servers"),
            tools_dir: root.join("tools"),
            fonts_dir: root.join("fonts"),
            media_dir: root.join("media"),
            authlib_dir: root.join("authlib"),
            root,
            is_portable,
        };

        for dir in [
            &paths.root,
            &paths.meta_dir,
            &paths.assets_dir,
            &paths.libraries_dir,
            &paths.versions_dir,
            &paths.runtimes_dir,
            &paths.instances_dir,
            &paths.mod_library_dir,
            &paths.servers_dir,
            &paths.tools_dir,
            &paths.fonts_dir,
            &paths.media_dir,
            &paths.authlib_dir,
        ] {
            fs::create_dir_all(dir)
                .map_err(|e| format!("Failed creating {}: {}", dir.display(), e))?;
        }

        Ok(paths)
    }

    pub fn instance_root(&self, instance_id: &str) -> PathBuf {
        self.instances_dir.join(instance_id)
    }

    pub fn instance_mc_dir(&self, instance_id: &str) -> PathBuf {
        self.instance_root(instance_id).join(".minecraft")
    }

    pub fn instance_natives_dir(&self, instance_id: &str) -> PathBuf {
        self.instance_root(instance_id).join("natives")
    }

    pub fn server_dir(&self, server_id: &str) -> PathBuf {
        self.servers_dir.join(server_id)
    }

    pub fn ensure_instance_dirs(&self, instance_id: &str) -> Result<PathBuf, String> {
        let mc_dir = self.instance_mc_dir(instance_id);
        for sub in [
            "mods",
            "resourcepacks",
            "shaderpacks",
            "saves",
            "screenshots",
            "config",
        ] {
            fs::create_dir_all(mc_dir.join(sub))
                .map_err(|e| format!("Failed creating instance subfolder {}: {}", sub, e))?;
        }
        fs::create_dir_all(self.instance_natives_dir(instance_id))
            .map_err(|e| format!("Failed creating natives dir: {}", e))?;
        Ok(mc_dir)
    }

    pub fn load_state(&self) -> AppStateData {
        if !self.state_file.exists() {
            return AppStateData::default();
        }
        match fs::read_to_string(&self.state_file) {
            Ok(raw) => serde_json::from_str(&raw).unwrap_or_default(),
            Err(_) => AppStateData::default(),
        }
    }

    pub fn save_state(&self, data: &AppStateData) -> Result<(), String> {
        let tmp = self.state_file.with_extension("json.tmp");
        let serialized = serde_json::to_string_pretty(data)
            .map_err(|e| format!("Failed serializing config: {}", e))?;
        fs::write(&tmp, serialized).map_err(|e| format!("Failed writing temp config: {}", e))?;
        fs::rename(&tmp, &self.state_file)
            .map_err(|e| format!("Failed replacing config file: {}", e))?;
        Ok(())
    }

    pub fn font_data_uri(&self, entry: &CustomFontEntry) -> Result<String, String> {
        let path = self.fonts_dir.join(&entry.filename);
        let bytes = fs::read(&path)
            .map_err(|e| format!("Failed reading font {}: {}", path.display(), e))?;
        let mime = match entry.format.as_str() {
            "woff2" => "font/woff2",
            "woff" => "font/woff",
            "opentype" => "font/otf",
            _ => "font/ttf",
        };
        let encoded = base64::engine::general_purpose::STANDARD.encode(bytes);
        Ok(format!("data:{};base64,{}", mime, encoded))
    }

    pub fn media_data_uri(&self, filename: &str) -> Result<String, String> {
        let path = self.media_dir.join(filename);
        let bytes = fs::read(&path)
            .map_err(|e| format!("Failed reading media {}: {}", path.display(), e))?;
        let ext = path
            .extension()
            .and_then(|s| s.to_str())
            .unwrap_or("png")
            .to_lowercase();
        let mime = match ext.as_str() {
            "jpg" | "jpeg" => "image/jpeg",
            "webp" => "image/webp",
            "gif" => "image/gif",
            _ => "image/png",
        };
        let encoded = base64::engine::general_purpose::STANDARD.encode(bytes);
        Ok(format!("data:{};base64,{}", mime, encoded))
    }
}

/// Hard-links a shared mod into an instance (zero duplicate disk space!), falling back to copy if needed.
pub fn link_or_copy(src: &Path, dst: &Path) -> Result<(), String> {
    if dst.exists() {
        let _ = fs::remove_file(dst);
    }
    if let Some(p) = dst.parent() {
        fs::create_dir_all(p).ok();
    }
    if fs::hard_link(src, dst).is_ok() {
        return Ok(());
    }
    fs::copy(src, dst)
        .map(|_| ())
        .map_err(|e| format!("Failed linking/copying {} -> {}: {}", src.display(), dst.display(), e))
}

fn resolve_portable_root() -> Option<PathBuf> {
    let exe = std::env::current_exe().ok()?;
    let exe_dir = exe.parent()?;

    #[cfg(target_os = "macos")]
    {
        if exe_dir.ends_with("Contents/MacOS") {
            if let Some(app_parent) = exe_dir.parent().and_then(|p| p.parent()).and_then(|p| p.parent()) {
                return Some(app_parent.join("tarn_data"));
            }
        }
    }

    Some(exe_dir.join("tarn_data"))
}

fn ensure_writable_dir(dir: &Path) -> bool {
    if fs::create_dir_all(dir).is_err() {
        return false;
    }
    let probe = dir.join(".write_probe");
    if fs::write(&probe, b"ok").is_ok() {
        let _ = fs::remove_file(&probe);
        true
    } else {
        false
    }
}
