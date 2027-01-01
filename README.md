# Zünder Launcher

Linux-native launcher setup for GTA VI (`game_scarlett_master.exe`) with multi-backend switching (`LarpCity`, `Tequila`, `VODKA Classic`), custom theme, and a `Potato` fallback profile. Ships no game files or runtime binaries and makes no runtime FPS claims (MIT licensed).

## Requirements

- Linux x86_64 with a **Mesh Shader (SM 6.6)** capable GPU (RTX 20-series+ / RX 6000+ / Intel Arc) and current Vulkan drivers (`nvidia-smi` working)
- `gcc`, `curl`, `unzip`, `python3`, and `umu-run` + `GE-Proton`
- Base `vodka-launcher` binary placed at `~/.local/share/vodka/runtime/vodka-launcher` (and symlinked to `zund-launcher`)

## Install

```bash
git clone https://github.com/NatriumTechnologies/zunder-launcher.git
cd zunder-launcher
chmod +x install.sh
./install.sh
```

The installer compiles `zund-brand.so`, installs `zund-launcher` / `gta6` / `larp-gta6` into `~/.local/bin/`, creates `.desktop` shortcuts, sets up `launcher-config.json`, and offers to download **LarpCity v1.4.3** / **Tequila v1.1.0** and install the optional KDE Plasma window theme.

Launch from your app menu (**Zünder Launcher**) or run:

```bash
zund-launcher
```

## How to Use

- **First launch:** Go to **Settings → Folders** and point **Game folder** to your `GTA6.Xbox...` directory, then run **Play ▾ → Prepare shaders only** once.
- **Switching backends:** Click the **`^`** arrow next to **Play** → **Launch with:** and pick **LarpCity**, **Tequila**, or **VODKA Classic**.
- **Potato mode:** Select **`Potato`** in **Settings Profile** if a scripted prestream or heavy mission crashes on 6–8 GB VRAM cards, then switch back to **`Profile 1`** afterward.
- **In-game hotkeys:**
  - `F9` — Performance / VRAM overlay
  - `F10` — In-game graphics & upscaler menu
  - `V` — Toggle first-person / third-person camera
- **CLI shortcuts:** `gta6` (VODKA Classic, `--prepare` supported), `larp-gta6` (LarpCity), and `zund-update` (auto-updates Zünder, LarpCity, and Tequila, then relaunches).
- **LarpCity Wine/RR patch:** [patches/larpcity-v1.4.3-tequila-wine-fixes.patch](patches/larpcity-v1.4.3-tequila-wine-fixes.patch) adds Tequila's `1/4`-mip `ResourceMinLODClamp` quantization (`#506`), Wine command-list allocator recycling every 100 uses (`#515`, `LARP_PC_LIST_USES=0` to disable), `16×` anisotropic filtering on anisotropic static samplers (`#93`), and DLSS Ray Reconstruction `Auto → Preset D` default for custom `larp.exe` builds.
- **Auto-updates:** Click **Updates** in the sidebar (or **Play ▾ → Check for updates**) to check and install the newest Zünder, LarpCity, and Tequila builds and automatically reopen Zünder (`VODKA Classic` is skipped since it was taken down).

## Troubleshooting

- **`exit status: 78` / "unsupported GPU: does not support mesh shaders":** Your dedicated GPU isn't being used or fell off the PCIe bus (common after sleep/suspend). Check `nvidia-smi`; if it errors, reboot.
- **`0x80000003` at `+0x2279daa` (streaming deadlock):** Do not set a manual `streamBudget` or `keptMipsMb` cap below automatic default (`null`). If it still happens in a mission, switch to the **`Potato`** profile.
- **Stale shaders after updating LarpCity / Tequila:** Open **Play ▾ → Clear shader cache**, then run **Prepare shaders only**.
- **Logs & Configs:**
  - Launcher config: `~/.config/vodka/launcher-config.json`
  - Custom env overrides: `~/.config/vodka/zund-env.conf` (editable via **Play ▾ → Debug / Env overrides**)
  - Launcher log: `~/.config/vodka/logs/launcher.log`
  - Game crash log: `~/.local/share/vodka/data/7952987A/crashes.log`
