use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "lowercase")]
pub enum ModLoader {
    Vanilla,
    Fabric,
    Quilt,
    Forge,
    NeoForge,
}

impl Default for ModLoader {
    fn default() -> Self {
        Self::Fabric
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct Instance {
    pub id: String,
    pub name: String,
    pub mc_version: String,
    #[serde(default)]
    pub loader: ModLoader,
    #[serde(default)]
    pub loader_version: Option<String>,
    #[serde(default = "default_icon")]
    pub icon: String,
    #[serde(default)]
    pub group: String,
    #[serde(default)]
    pub memory_mb: Option<u32>,
    #[serde(default)]
    pub java_path: Option<String>,
    #[serde(default)]
    pub jvm_args: Option<String>,
    #[serde(default)]
    pub playtime_secs: u64,
    #[serde(default)]
    pub last_played: Option<String>,
    pub created_at: String,
    #[serde(default)]
    pub notes: String,
}

fn default_icon() -> String {
    "block".to_string()
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct SharedMod {
    pub id: String,
    pub filename: String,
    pub title: String,
    #[serde(default)]
    pub project_id: Option<String>,
    #[serde(default)]
    pub version_number: Option<String>,
    #[serde(default)]
    pub mc_versions: Vec<String>,
    #[serde(default)]
    pub loaders: Vec<String>,
    pub source: String,
    pub size_bytes: u64,
    pub added_at: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct InstallModResult {
    pub main_mod: String,
    pub dependencies: Vec<String>,
    pub applied_to_instance: Option<String>,
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "lowercase")]
pub enum ServerSoftware {
    Paper,
    Fabric,
    Purpur,
}

impl Default for ServerSoftware {
    fn default() -> Self {
        Self::Paper
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ServerProfile {
    pub id: String,
    pub name: String,
    #[serde(default)]
    pub software: ServerSoftware,
    pub mc_version: String,
    #[serde(default)]
    pub memory_mb: u32,
    #[serde(default = "default_server_port")]
    pub port: u16,
    #[serde(default = "default_max_players")]
    pub max_players: u32,
    #[serde(default = "default_motd")]
    pub motd: String,
    #[serde(default)]
    pub online_mode: bool,
    #[serde(default = "default_true")]
    pub eula_accepted: bool,
    pub created_at: String,
}

fn default_server_port() -> u16 {
    25565
}
fn default_max_players() -> u32 {
    20
}
fn default_motd() -> String {
    "A Minecraft Server hosted with Tarn".to_string()
}
fn default_true() -> bool {
    true
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "lowercase")]
pub enum AccountKind {
    Offline,
    ElyBy,
    Authlib,
    Microsoft,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct Account {
    pub id: String,
    pub kind: AccountKind,
    pub username: String,
    pub uuid: String,
    #[serde(default)]
    pub access_token: Option<String>,
    #[serde(default)]
    pub refresh_token: Option<String>,
    #[serde(default)]
    pub auth_server_url: Option<String>,
    #[serde(default)]
    pub expires_at: Option<i64>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct CustomFontEntry {
    pub id: String,
    pub name: String,
    pub filename: String,
    pub format: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct LauncherSettings {
    pub ui_style: String,
    pub theme_preset: String,
    pub accent_color: String,
    pub font_family: String,
    pub font_scale: f32,
    pub surface_blur: u32,
    pub card_radius: u32,
    pub animation_speed: String,
    pub ambience: String,
    pub sidebar_media: Option<String>,
    pub background_image: Option<String>,
    pub background_opacity: f32,
    pub background_blur: u32,
    pub default_memory_mb: u32,
    pub default_java_path: Option<String>,
    pub auto_download_java: bool,
    pub default_jvm_args: String,
    pub auto_copy_screenshots: bool,
    pub close_on_launch: bool,
    pub hide_authlib_server_name: bool,
    pub msa_client_id: Option<String>,
    pub custom_fonts: Vec<CustomFontEntry>,
}

impl Default for LauncherSettings {
    fn default() -> Self {
        Self {
            ui_style: "native".to_string(),
            theme_preset: "graphite".to_string(),
            accent_color: "#3fb950".to_string(),
            font_family: "Inter".to_string(),
            font_scale: 1.0,
            surface_blur: 14,
            card_radius: 10,
            animation_speed: "normal".to_string(),
            ambience: "none".to_string(),
            sidebar_media: None,
            background_image: None,
            background_opacity: 0.22,
            background_blur: 6,
            default_memory_mb: 4096,
            default_java_path: None,
            auto_download_java: true,
            default_jvm_args: "-XX:+UseG1GC -XX:+UnlockExperimentalVMOptions -XX:G1NewSizePercent=20 -XX:G1ReservePercent=20 -XX:MaxGCPauseMillis=50 -XX:G1HeapRegionSize=32M".to_string(),
            auto_copy_screenshots: true,
            close_on_launch: false,
            hide_authlib_server_name: true,
            msa_client_id: None,
            custom_fonts: Vec::new(),
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct AppStateData {
    #[serde(default)]
    pub instances: Vec<Instance>,
    #[serde(default)]
    pub shared_mods: Vec<SharedMod>,
    #[serde(default)]
    pub servers: Vec<ServerProfile>,
    #[serde(default)]
    pub accounts: Vec<Account>,
    #[serde(default)]
    pub active_account_id: Option<String>,
    #[serde(default)]
    pub settings: LauncherSettings,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct JavaInstallation {
    pub path: String,
    pub version: String,
    pub major: u32,
    pub vendor: String,
    pub portable: bool,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct MinecraftVersionSummary {
    pub id: String,
    pub r#type: String,
    pub release_time: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct LaunchProgressEvent {
    pub instance_id: String,
    pub stage: String,
    pub message: String,
    pub percent: f32,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct GameLogEvent {
    pub instance_id: String,
    pub stream: String,
    pub line: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct GameExitEvent {
    pub instance_id: String,
    pub exit_code: Option<i32>,
    pub playtime_added_secs: u64,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ServerLogEvent {
    pub server_id: String,
    pub stream: String,
    pub line: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ServerExitEvent {
    pub server_id: String,
    pub exit_code: Option<i32>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct PlayitEvent {
    pub running: bool,
    pub line: Option<String>,
    pub claim_url: Option<String>,
    pub public_address: Option<String>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct InstalledMod {
    pub filename: String,
    pub enabled: bool,
    pub size_bytes: u64,
    pub is_shared: bool,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ScreenshotCopiedEvent {
    pub instance_id: String,
    pub filename: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct MsaDeviceCodeResponse {
    pub user_code: String,
    pub device_code: String,
    pub verification_uri: String,
    pub expires_in: u64,
    pub interval: u64,
    pub message: String,
}
