# Zünder Launcher

Custom Linux-native launcher layer and multi-backend wrapper for GTA VI on Linux (`Tequila`, `LarpCity`, and `VODKA Classic`), featuring a pure-black + purple (`#a855f7`) Obsidian theme, animated ZÜNDER splash, Tequila UI QoL tools, and ready-to-use profiles.

## Features Included

- **Multi-Backend Switcher (`Launch with:`)** inside the **Play** menu:
  - **Tequila**
  - **LarpCity**
  - **VODKA Classic**
- **Tequila-inspired UI Tools** inside the **Play** menu:
  - **Clear shader cache** (1-click cleanup of `vodka` / `larp` shader & pipeline caches)
  - **Debug / Env overrides** (`LARP_MESH_PACK=0`, `LARP_DRIVER_CACHE_TRIM=1`, `LARP_PC_KEPT_BY_ROOM=1`, `LARP_FAST_DEFAULTS=1`, plus custom `KEY=VALUE` lines saved to `~/.config/vodka/zund-env.conf`)
- **Custom Zünder Branding & Theme**:
  - Animated palm-tree-U + coconuts loadup splash & `ZÜNDER BY SIEGE` branding
  - Forced `#000000` + `#a855f7` default theme
  - `Natrium` & `GitHub Sponsor (@natriumtechnologies)` sidebar cards
  - Custom `zund-launcher` & `gta6` desktop icons + `.desktop` entries
- **Pre-configured Profiles** (`config/launcher-config.example.json`):
  - **`Profile 1`**: Balanced quality + stability (`series-s`, hardware RT, DLSS Preset K, automatic stream budget)
  - **`Potato (Mission)`**: Ultra-low settings for getting past heavy scripted prestream missions
- **CLI Direct Launchers**:
  - `zund-launcher` / `zunder-launcher` — GUI launcher
  - `gta6` — direct VODKA Classic launch (`--prepare` supported)
  - `larp-gta6` — direct LarpCity launch
- **Optional KDE Plasma 6 Window Theme** (`aurorae/Zunder/`):
  - 1:1 pure-black `#000000` Zünder window decoration with top-left app icon and minimal `– □ ×` controls.

## Quick Setup

1. Make sure you have `gcc`, `curl`, `unzip`, `python3`, and `umu-run` / Proton installed, plus the base `vodka-launcher` binary in `~/.local/share/vodka/runtime/vodka-launcher` (and symlinked as `zund-launcher`).
2. Clone this repo and run the installer:

```bash
git clone <your-private-repo-url> zunder-launcher
cd zunder-launcher
chmod +x install.sh
./install.sh
```

3. Open **Zünder Launcher** from your app menu or run:

```bash
zund-launcher
```

## Layout

- `src/zund-brand.c` — `LD_PRELOAD` WebKitGTK/GTK3 customization & UI feature injection
- `bin/` — `zund-launcher`, `vodka-launcher`, `gta6`, `larp-gta6`
- `config/launcher-config.example.json` — default `Profile 1` + `Potato (Mission)` config template
- `assets/` — Zünder, GTA VI, and Natrium icons
- `aurorae/Zunder/` — optional KDE Plasma 6 window decoration theme
