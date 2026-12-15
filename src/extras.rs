use crate::models::{CustomFontEntry, ScreenshotCopiedEvent};
use crate::storage::LauncherPaths;
use notify::{EventKind, RecommendedWatcher, RecursiveMode, Watcher};
use rand::seq::SliceRandom;
use rand::Rng;
use std::fs;
use std::path::PathBuf;
use std::sync::mpsc;
use std::thread;
use std::time::Duration;
use tauri::{AppHandle, Emitter};
use uuid::Uuid;

const ADJECTIVES: &[&str] = &[
    "Slate", "Moss", "Frost", "Cedar", "Ash", "Flint", "Drift", "Birch", "Pine", "Crisp",
    "Stone", "Dusk", "Creek", "Ridge", "Quartz", "Cloud", "Shale", "Alder", "Brook", "Vale",
];

const NOUNS: &[&str] = &[
    "Fox", "Wren", "Warden", "Strider", "Crafter", "Lynx", "Walker", "Miner", "Scout", "Crow",
    "Hound", "Moth", "Badger", "Golem", "Hawk", "Otter", "Finch", "Rover", "Drake", "Bear",
];

pub fn generate_random_username() -> String {
    let mut rng = rand::thread_rng();
    let adj = ADJECTIVES.choose(&mut rng).copied().unwrap_or("Slate");
    let noun = NOUNS.choose(&mut rng).copied().unwrap_or("Crafter");
    let num: u16 = rng.gen_range(10..999);
    format!("{}{}{}", adj, noun, num)
}

pub fn start_screenshot_watcher(
    app: AppHandle,
    instance_id: String,
    screenshots_dir: PathBuf,
) -> Option<RecommendedWatcher> {
    fs::create_dir_all(&screenshots_dir).ok();
    let (tx, rx) = mpsc::channel();
    let mut watcher = RecommendedWatcher::new(
        move |res| {
            let _ = tx.send(res);
        },
        notify::Config::default(),
    )
    .ok()?;

    watcher
        .watch(&screenshots_dir, RecursiveMode::NonRecursive)
        .ok()?;

    thread::spawn(move || {
        while let Ok(res) = rx.recv() {
            let Ok(event) = res else { continue };
            if !matches!(event.kind, EventKind::Create(_) | EventKind::Modify(_)) {
                continue;
            }
            for path in event.paths {
                let is_png = path
                    .extension()
                    .and_then(|e| e.to_str())
                    .map(|e| e.eq_ignore_ascii_case("png"))
                    .unwrap_or(false);
                if !is_png || !path.exists() {
                    continue;
                }
                thread::sleep(Duration::from_millis(260));
                if copy_png_to_clipboard(&path).is_ok() {
                    let filename = path
                        .file_name()
                        .and_then(|s| s.to_str())
                        .unwrap_or("screenshot.png")
                        .to_string();
                    let _ = app.emit(
                        "screenshot-copied",
                        ScreenshotCopiedEvent {
                            instance_id: instance_id.clone(),
                            filename,
                        },
                    );
                }
            }
        }
    });

    Some(watcher)
}

fn copy_png_to_clipboard(path: &PathBuf) -> Result<(), String> {
    let img = image::open(path)
        .map_err(|e| format!("Failed decoding PNG: {}", e))?
        .to_rgba8();
    let (width, height) = img.dimensions();
    let mut clipboard =
        arboard::Clipboard::new().map_err(|e| format!("Clipboard unavailable: {}", e))?;
    clipboard
        .set_image(arboard::ImageData {
            width: width as usize,
            height: height as usize,
            bytes: std::borrow::Cow::Owned(img.into_raw()),
        })
        .map_err(|e| format!("Failed copying image to clipboard: {}", e))?;
    Ok(())
}

pub fn pick_and_import_font(paths: &LauncherPaths) -> Result<Option<(CustomFontEntry, String)>, String> {
    let picked = rfd::FileDialog::new()
        .set_title("Choose Custom Font File")
        .add_filter("Fonts", &["ttf", "otf", "woff2", "woff"])
        .pick_file();

    let Some(src) = picked else {
        return Ok(None);
    };

    let ext = src
        .extension()
        .and_then(|s| s.to_str())
        .unwrap_or("ttf")
        .to_lowercase();
    let format = match ext.as_str() {
        "otf" => "opentype",
        "woff2" => "woff2",
        "woff" => "woff",
        _ => "truetype",
    }
    .to_string();

    let stem = src
        .file_stem()
        .and_then(|s| s.to_str())
        .unwrap_or("CustomFont")
        .replace(['_', '-'], " ");
    let id = Uuid::new_v4().to_string();
    let filename = format!("{}.{}", id, ext);
    let dest = paths.fonts_dir.join(&filename);

    fs::copy(&src, &dest).map_err(|e| format!("Failed copying font file: {}", e))?;

    let entry = CustomFontEntry {
        id,
        name: stem,
        filename,
        format,
    };
    let uri = paths.font_data_uri(&entry)?;
    Ok(Some((entry, uri)))
}

pub fn pick_and_import_media(
    paths: &LauncherPaths,
    prefix: &str,
    title: &str,
) -> Result<Option<(String, String)>, String> {
    let picked = rfd::FileDialog::new()
        .set_title(title)
        .add_filter("Images & GIFs", &["png", "jpg", "jpeg", "webp", "gif"])
        .pick_file();

    let Some(src) = picked else {
        return Ok(None);
    };

    let ext = src
        .extension()
        .and_then(|s| s.to_str())
        .unwrap_or("png")
        .to_lowercase();
    let filename = format!("{}-{}.{}", prefix, Uuid::new_v4(), ext);
    let dest = paths.media_dir.join(&filename);
    fs::copy(&src, &dest).map_err(|e| format!("Failed copying image: {}", e))?;

    let uri = paths.media_data_uri(&filename)?;
    Ok(Some((filename, uri)))
}

pub fn pick_java_executable() -> Option<String> {
    let dialog = rfd::FileDialog::new().set_title("Select Java Executable");
    let dialog = if cfg!(target_os = "windows") {
        dialog.add_filter("Java Executable", &["exe"])
    } else {
        dialog
    };
    dialog.pick_file().map(|p| p.to_string_lossy().to_string())
}

pub fn open_path_in_os(path: &PathBuf) -> Result<(), String> {
    #[cfg(target_os = "windows")]
    {
        std::process::Command::new("explorer")
            .arg(path)
            .spawn()
            .map_err(|e| format!("Failed opening Explorer: {}", e))?;
    }
    #[cfg(target_os = "macos")]
    {
        std::process::Command::new("open")
            .arg(path)
            .spawn()
            .map_err(|e| format!("Failed opening Finder: {}", e))?;
    }
    #[cfg(target_os = "linux")]
    {
        std::process::Command::new("xdg-open")
            .arg(path)
            .spawn()
            .map_err(|e| format!("Failed opening file manager: {}", e))?;
    }
    Ok(())
}

pub fn open_url_in_os(url: &str) -> Result<(), String> {
    if !url.starts_with("https://") && !url.starts_with("http://") {
        return Err("Invalid URL".to_string());
    }
    #[cfg(target_os = "windows")]
    {
        std::process::Command::new("cmd")
            .args(["/C", "start", "", url])
            .spawn()
            .map_err(|e| format!("Failed opening browser: {}", e))?;
    }
    #[cfg(target_os = "macos")]
    {
        std::process::Command::new("open")
            .arg(url)
            .spawn()
            .map_err(|e| format!("Failed opening browser: {}", e))?;
    }
    #[cfg(target_os = "linux")]
    {
        std::process::Command::new("xdg-open")
            .arg(url)
            .spawn()
            .map_err(|e| format!("Failed opening browser: {}", e))?;
    }
    Ok(())
}
