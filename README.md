<div align="center">

<img src="icons/icon.png" width="96" height="96" alt="Tarn Logo" />

# Tarn

**A ~1.7 MB portable, zero-bloat Minecraft launcher & server host written in native C++20.**

[![Build](https://github.com/solustrin/TarnMC/actions/workflows/build.yml/badge.svg)](https://github.com/solustrin/TarnMC/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/solustrin/TarnMC?include_prereleases&style=flat&color=3fb950)](https://github.com/solustrin/TarnMC/releases)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)](#building-from-source)
[![Platforms](https://img.shields.io/badge/Platforms-Windows%20%7C%20macOS%20%7C%20Linux-2ea043)](#downloads)
[![License](https://img.shields.io/badge/License-GPLv3-blue)](LICENSE)

</div>

---

## Why Tarn?

Most Minecraft launchers bundle a 200+ MB Electron/Chromium runtime or scatter dozens of DLLs across system directories. **Tarn** is built in native **C++20** directly on top of your OS's built-in WebView (`WebView2` on Windows, `WKWebView` on macOS, `WebKit2GTK` on Linux) and native networking/crypto APIs (`WinHTTP`/`BCrypt`, `libcurl`/`Security`/`CommonCrypto`, `OpenSSL`).

It compiles down to a single **~1.7 MB** executable and keeps everything—instances, mods, skins, servers, fonts, and portable Java runtimes—inside one self-contained `tarn_data/` folder.

---

## Features

### Instances & Mod Loaders
- **All Major Loaders:** Create and manage **Vanilla**, **Fabric**, **NeoForge**, **Forge**, and **Quilt** instances side by side.
- **Auto-Managed Portable Java:** Reads `javaVersion.majorVersion` directly from Mojang metadata (Java 8, 17, 21, and **Java 25 for Minecraft 26.x+**) and automatically downloads portable Eclipse Temurin JREs into `tarn_data/runtimes/`.
- **Per-Instance Controls:** Custom instance icons (built-in icon set or uploaded images), memory allocation, custom JVM arguments, Java path overrides, playtime tracking, and automatic F2 screenshot-to-clipboard copying.

### Built-in 3D Skin Changer
- **Interactive 3D Preview:** Drag-to-rotate 3D character viewer with Front/Back presets, Auto-Spin, and **Classic (Steve)** / **Slim (Alex)** arm model switching.
- **Upload or Import:** Upload custom `64×64`, `64×32`, or HD PNG skins from disk, or fetch any existing player's skin by Minecraft username.
- **Works Across Every Account Type:**
  - **Offline:** Automatic in-game skin injection via Tarn's built-in localhost Yggdrasil server (`RSA-2048` / `SHA1withRSA`) and embedded `TarnSkinAgent` Java agent—renders in both **singleplayer** and **`online-mode=false` multiplayer** servers.
  - **Microsoft (MSA) & Custom Authlib-Injector:** Upload, refresh, and reset live skins directly from Tarn.
  - **Ely.by:** Refresh cached skins in one click with quick access to the Ely.by skin cabinet.

### Shared Mod Library & Modrinth Discover
- **Zero-Duplicate Mod Library:** Download mods from **Modrinth** or import local `.jar` files once into `tarn_data/mod_library/`, then toggle them on/off per instance via hard-links with zero duplicate disk usage.
- **Full Modrinth Browser:** Search **Mods**, **Modpacks**, **Resource Packs**, and **Shaders** with infinite scroll, sorting, direct-to-instance installation, and **automatic dependency resolution** (Fabric API, Cloth Config, YACL, etc.).

### Portable Server Hosting & Public Address Tunnels
- **5 Server Platforms:** Spin up portable **Vanilla**, **Paper**, **Fabric**, **NeoForge**, or **Purpur** servers with isolated per-server mod/plugin management (Modrinth browser, local `.jar` inspector, and one-click client-to-server mod sync).
- **Live Server Console:** Interactive console with **command autocomplete**, automatic TCP port availability & conflict checks before launch, and graceful `stop` shutdown on close or delete.
- **Multi-Provider Public Address:** Share your server without port forwarding using three built-in tunnel options, plus one-click Local / LAN / Public IP copy chips:
  - **Playit.gg** — auto-downloaded agent with a free permanent static IP.
  - **Pinggy** — instant zero-account free TCP tunnel via your OS's built-in OpenSSH.
  - **Bore** — native C++20 `bore` TCP relay client for custom/self-hosted relay servers.

### Flexible Accounts
- **Offline** (deterministic UUID v3 + CSPRNG random name generator)
- **Microsoft (MSA)** via Device Code OAuth2 with automatic token refresh
- **Ely.by** & **Custom Authlib-Injector** servers

### Deep UI Customization
- **5 UI Styles:** Live switcher between **Native**, **Glass (Classic)**, **Minimal**, **Retro**, and **Cozy**.
- **6 Color Themes + Custom Accent:** **Graphite**, **OLED Pitch**, **Catppuccin**, **Rosé Pine**, **Nord**, and **Paper Light**, plus custom accent color picker, corner radius, blur, and transition speed controls.
- **Fonts & Media:** Built-in web fonts + custom `.ttf` / `.otf` / `.woff2` importer, animated background effects (**Dot Grid**, **Snow**, **Aurora**), custom window wallpapers, and animated sidebar GIFs.

---

## Downloads

Download pre-built binaries from [**GitHub Releases**](https://github.com/solustrin/TarnMC/releases) or [**GitHub Actions**](https://github.com/solustrin/TarnMC/actions):

| Platform | Package |
| :--- | :--- |
| **Windows (x64)** | `Tarn-Windows-x64-Portable.zip` — extract and run `tarn.exe` |
| **macOS (Apple Silicon M1–M4)** | `Tarn-macOS-AppleSilicon.dmg` / `.app.zip` |
| **macOS (Intel)** | `Tarn-macOS-Intel.dmg` / `.app.zip` |

> **macOS Gatekeeper note:** Builds are currently unsigned. If macOS blocks the app on first launch, clear the quarantine flag:
> ```bash
> xattr -dr com.apple.quarantine /path/to/Tarn.app
> ```

---

## Portable Data Layout

All launcher state lives in `tarn_data/` alongside `tarn.exe` (or inside your user data directory if launched from a read-only path). Move or delete one folder to back up, migrate, or cleanly uninstall.

```text
tarn_data/
├── state.json       # Instances, accounts, servers, and UI settings
├── instances/       # Isolated .minecraft directories per instance
├── mod_library/     # Shared mod JAR store (hard-linked into instances)
├── servers/         # Portable Minecraft server installations & worlds
├── runtimes/        # Auto-downloaded portable Eclipse Temurin JREs
├── skins/           # Cached & offline custom player skins
├── assets/          # Shared Mojang game assets
├── libraries/       # Shared game & loader libraries
├── authlib/         # authlib-injector & embedded tarn-skin-agent
├── fonts/           # Imported custom UI fonts
└── media/           # Custom icons, wallpapers, and sidebar graphics
```

---

## Building From Source

### Windows (Visual Studio 2022 MSVC)
Requires Visual Studio 2022 with C++ Desktop Development and the WebView2 static SDK placed in `third_party/webview2/` (see [`.github/workflows/build.yml`](.github/workflows/build.yml) for the exact NuGet fetch steps).

```bat
build_windows.bat
```
Output: `build\tarn.exe`

### macOS (Xcode Command Line Tools + CMake)
```bash
python3 scripts/embed_ui.py
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```
Output: `build/Tarn.app`

### Linux (CMake + GTK3 / WebKit2GTK)
Install `cmake`, `pkg-config`, `libgtk-3-dev`, `libwebkit2gtk-4.1-dev`, `libcurl4-openssl-dev`, and `libssl-dev`, then:

```bash
python3 scripts/embed_ui.py
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```
Output: `build/tarn`

---

## License

Released under the [GNU General Public License v3.0](LICENSE).
