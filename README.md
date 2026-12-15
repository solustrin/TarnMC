<div align="center">

<img src="icons/icon.png" width="96" height="96" alt="Tarn Logo" />

# Tarn

**A fast, portable, zero-bloat Minecraft launcher & server host built with Rust + Tauri v2.**

[![Build](https://github.com/solustrin/TarnMC/actions/workflows/build.yml/badge.svg)](https://github.com/solustrin/TarnMC/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/solustrin/TarnMC?include_prereleases&style=flat&color=3fb950)](https://github.com/solustrin/TarnMC/releases)
[![Rust](https://img.shields.io/badge/Rust-Tauri%20v2-orange?logo=rust&logoColor=white)](https://tauri.app)
[![Platforms](https://img.shields.io/badge/Platforms-Windows%20%7C%20macOS%20(arm64%20%26%20x64)-2ea043)](#downloads)
[![License](https://img.shields.io/badge/License-MIT-blue)](LICENSE)

</div>

---

## Why Tarn?

Most modern Minecraft launchers either bundle a 200 MB Electron/Chromium runtime or dozens of legacy Qt DLLs scattered across AppData. **Tarn** compiles down to a single **~5.5 MB** native executable (~28 MB RAM at idle) using your OS's native WebView, stores everything in one portable folder, and handles modded Minecraft + server hosting out of the box.

## Features

| Category | Highlights |
| :--- | :--- |
| **100% Portable** | All instances, mods, assets, libraries, servers, custom fonts, and portable Java runtimes live in `tarn_data/` right next to `tarn.exe` (or `Tarn.app`). Move or delete one folder to migrate or cleanly uninstall. |
| **Auto-Managed Java** | Reads the exact `javaVersion.majorVersion` from Mojang metadata (Java 8, 17, 21, **Java 25 for MC 26.x+**) and automatically downloads a portable Eclipse Temurin JRE into `tarn_data/runtimes/`. |
| **Modded First** | Built-in **Fabric**, **NeoForge**, **Forge**, and **Quilt** loader support—no bloated Vanilla clutter. |
| **Shared Mod Library + Auto-Deps** | Download from **Modrinth** (infinite scroll + sorting) or import local `.jar` files **once** into `tarn_data/mod_library/`. Tarn automatically resolves & installs required dependencies (Fabric API, Cloth Config, YACL, etc.) and hard-links mods into any instance with zero duplicate disk space. |
| **Server Hosting + `playit.gg`** | Spin up portable **Paper**, **Fabric**, or **Purpur** servers with live interactive console, Local/LAN/Public IP copy chips, a built-in **Fabric Server Mod Manager** (with one-click client-to-server mod sync), and integrated **playit.gg** tunneling so friends can join without port forwarding. |
| **Flexible Accounts** | **Offline** (UUID v3 + CSPRNG random name), **Ely.by** (auto `authlib-injector` skins), **Custom Authlib-Injector**, and **Microsoft (MSA)** Device Code OAuth2. |
| **5 UI Styles & Deep Customization** | Live switcher between **Native**, **Glass (Classic)**, **Minimal**, **Retro**, and **Cozy** styles · 6 curated color themes (**Graphite**, **OLED Pitch**, **Catppuccin**, **Rosé Pine**, **Nord**, **Paper Light**) · Custom `.ttf`/`.otf`/`.woff2` font importer · Custom wallpapers & sidebar GIFs · Freesm-style auto-copy F2 screenshots to clipboard. |

---

## Downloads

Grab the latest pre-built binaries from the [**GitHub Releases**](https://github.com/solustrin/TarnMC/releases) page or the [**Actions**](https://github.com/solustrin/TarnMC/actions) tab:

- **Windows (x64):** `Tarn-Windows-x64-Portable.zip` (extract & run `tarn.exe`)
- **macOS (Apple Silicon M1–M4):** `Tarn-macOS-AppleSilicon.dmg` / `.app.zip`
- **macOS (Intel):** `Tarn-macOS-Intel.dmg` / `.app.zip`

> **macOS note:** Because builds are unsigned, if macOS Gatekeeper warns on first open, run:
> ```bash
> xattr -dr com.apple.quarantine /path/to/Tarn.app
> ```

---

## Building From Source

Requires only [Rust](https://rustup.rs/) (no Node.js, no Electron, no Qt required):

```bash
git clone https://github.com/solustrin/TarnMC.git
cd TarnMC
cargo build --release
```

The standalone executable will be built at `target/release/tarn.exe` (Windows) or `target/release/tarn` (macOS/Linux). To produce `.dmg` / `.msi` installers:

```bash
cargo install tauri-cli --version "^2" --locked
cargo tauri build
```

---

## Portable Directory Layout

```text
Tarn/
├── tarn.exe (or Tarn.app)
└── tarn_data/
    ├── config.json         # Instances, servers, accounts & appearance
    ├── instances/          # Isolated per-instance .minecraft folders
    ├── mod_library/        # Shared .jar mods (hard-linked into instances & servers)
    ├── servers/            # Portable Paper / Fabric / Purpur servers
    ├── runtimes/           # Auto-downloaded portable Eclipse Temurin JREs
    ├── tools/              # Portable playit.gg tunnel binary
    ├── assets/ & libraries/# Shared Mojang files across all instances
    ├── fonts/ & media/     # Imported custom fonts, wallpapers & sidebar GIFs
    └── authlib/            # Cached authlib-injector.jar
```

---

## License

Released under the [MIT License](LICENSE).
