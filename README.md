<div align="center">

<img src="icons/icon.png" width="96" height="96" alt="Tarn Logo" />

# Tarn

**A ~1.3 MB portable, zero-bloat Minecraft launcher & server host written in native C++20.**

[![Build](https://github.com/solustrin/TarnMC/actions/workflows/build.yml/badge.svg)](https://github.com/solustrin/TarnMC/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/solustrin/TarnMC?include_prereleases&style=flat&color=3fb950)](https://github.com/solustrin/TarnMC/releases)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)](#building-from-source)
[![Platforms](https://img.shields.io/badge/Platforms-Windows%20%7C%20macOS%20(arm64%20%26%20x64)-2ea043)](#downloads)
[![License](https://img.shields.io/badge/License-GPLv3-blue)](LICENSE)

</div>

---

## Why Tarn?

Most Minecraft launchers ship a 200 MB Electron/Chromium runtime or dozens of legacy Qt DLLs scattered across AppData. **Tarn** is written in clean **native C++20** using your OS's built-in WebView (`WebView2` on Windows, `WKWebView` on macOS) and native OS networking/crypto (`WinHTTP`/`BCrypt` on Windows, `libcurl`/`CommonCrypto` on macOS)—compiling down to a single **~1.3 MB** executable with everything stored inside one portable folder.

## Features

| Category | Highlights |
| :--- | :--- |
| **100% Portable (~1.3 MB)** | All instances, mods, assets, libraries, servers, custom fonts, and portable Java runtimes live in `tarn_data/` right next to `tarn.exe` (or `Tarn.app`). Move or delete one folder to migrate or cleanly uninstall. |
| **Auto-Managed Java** | Reads the exact `javaVersion.majorVersion` from Mojang metadata (Java 8, 17, 21, **Java 25 for MC 26.x+**) and automatically downloads a portable Eclipse Temurin JRE into `tarn_data/runtimes/`. |
| **Modded First** | Built-in **Fabric**, **NeoForge**, **Forge**, and **Quilt** loader support—no Vanilla clutter. |
| **Shared Mod Library + Auto-Deps** | Download from **Modrinth** (infinite scroll + sorting) or import local `.jar` files **once** into `tarn_data/mod_library/`. Automatically resolves & installs required dependencies (Fabric API, Cloth Config, YACL, etc.) and hard-links mods into any instance with zero duplicate disk space. |
| **Server Hosting + Built-in Public Address** | Spin up portable **Paper**, **Fabric**, or **Purpur** servers with live interactive console, Local/LAN/Public IP copy chips, a built-in **Fabric Server Mod Manager** (with one-click client-to-server mod sync), and a **native C++20 Public Address tunnel (`bore.pub`)** built right into the executable—1 click for a public IP, zero accounts, zero external tunnel binaries, zero port forwarding. |
| **Flexible Accounts** | **Offline** (UUID v3 + CSPRNG random name), **Ely.by** (auto `authlib-injector` skins), **Custom Authlib-Injector**, and **Microsoft (MSA)** Device Code OAuth2. |
| **5 UI Styles & Deep Customization** | Live switcher between **Native**, **Glass (Classic)**, **Minimal**, **Retro**, and **Cozy** styles · 6 curated color themes (**Graphite**, **OLED Pitch**, **Catppuccin**, **Rosé Pine**, **Nord**, **Paper Light**) · Custom `.ttf`/`.otf`/`.woff2` font importer · Custom wallpapers & sidebar GIFs · Auto-copy F2 screenshots to clipboard. |

---

## Downloads

Grab the latest pre-built binaries from [**GitHub Releases**](https://github.com/solustrin/TarnMC/releases) or [**Actions**](https://github.com/solustrin/TarnMC/actions):

- **Windows (x64):** `Tarn-Windows-x64-Portable.zip` (extract & run `tarn.exe`)
- **macOS (Apple Silicon M1–M4):** `Tarn-macOS-AppleSilicon.dmg` / `.app.zip`
- **macOS (Intel):** `Tarn-macOS-Intel.dmg` / `.app.zip`

> **macOS note:** Because builds are unsigned, if macOS Gatekeeper warns on first open, run:
> ```bash
> xattr -dr com.apple.quarantine /path/to/Tarn.app
> ```

---

## Building From Source

### Windows (Visual Studio 2022 MSVC)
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

---

## License

Released under the [GNU General Public License v3.0](LICENSE).
