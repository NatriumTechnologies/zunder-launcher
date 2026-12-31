#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
NON_INTERACTIVE=0
if [ "${1:-}" = "--non-interactive" ]; then
  NON_INTERACTIVE=1
fi
BIN_DIR="$HOME/.local/bin"
APP_DIR="$HOME/.local/share/applications"
ICON_DIR="$HOME/.local/share/icons/hicolor/256x256/apps"
VODKA_RUNTIME="$HOME/.local/share/vodka/runtime"
LARP_RUNTIME="$HOME/.local/share/larp/runtime"
TEQUILA_RUNTIME="$HOME/.local/share/tequila/runtime"
CFG_DIR="$HOME/.config/vodka"

echo "=== Zünder Launcher Installer ==="

for cmd in gcc curl unzip python3; do
  if ! command -v "$cmd" >/dev/null 2>&1; then
    echo "Error: missing required command '$cmd'. Please install it first." >&2
    exit 1
  fi
done

mkdir -p "$BIN_DIR" "$APP_DIR" "$ICON_DIR" "$VODKA_RUNTIME" "$CFG_DIR"

echo "[1/5] Compiling zund-brand.so..."
gcc -shared -fPIC -O2 "$REPO_DIR/src/zund-brand.c" -o "$VODKA_RUNTIME/zund-brand.so" -ldl
cp "$REPO_DIR/src/zund-brand.c" "$VODKA_RUNTIME/zund-brand.c"

echo "[2/5] Installing launcher wrappers and icons..."
install -m 755 "$REPO_DIR/bin/zund-launcher" "$BIN_DIR/zund-launcher"
install -m 755 "$REPO_DIR/bin/vodka-launcher" "$BIN_DIR/vodka-launcher"
install -m 755 "$REPO_DIR/bin/gta6" "$BIN_DIR/gta6"
install -m 755 "$REPO_DIR/bin/larp-gta6" "$BIN_DIR/larp-gta6"
install -m 755 "$REPO_DIR/bin/zund-update" "$BIN_DIR/zund-update"
ln -sf zund-launcher "$BIN_DIR/zunder-launcher"

install -m 644 "$REPO_DIR/assets/zund-launcher.png" "$ICON_DIR/zund-launcher.png"
install -m 644 "$REPO_DIR/assets/gta6.png" "$ICON_DIR/gta6.png"
install -m 644 "$REPO_DIR/assets/natrium-icon.png" "$VODKA_RUNTIME/natrium-icon.png"

echo "[3/5] Installing desktop shortcuts..."
cat > "$APP_DIR/zund-launcher.desktop" <<EOF
[Desktop Entry]
Version=1.0
Type=Application
Name=Zünder Launcher
Comment=Launch GTA VI via Zünder Launcher
Exec=$BIN_DIR/zund-launcher
Icon=$ICON_DIR/zund-launcher.png
StartupWMClass=zund-launcher
Terminal=false
Categories=Game;
StartupNotify=true
EOF

cat > "$APP_DIR/gta6-vodka.desktop" <<EOF
[Desktop Entry]
Version=1.0
Type=Application
Name=GTA VI (VODKA Classic)
Comment=Launch GTA VI via VODKA Classic
Exec=$BIN_DIR/gta6
Icon=gta6
StartupWMClass=vodka.exe
Terminal=false
Categories=Game;
StartupNotify=true
EOF

cat > "$APP_DIR/larp-gta6.desktop" <<EOF
[Desktop Entry]
Version=1.0
Type=Application
Name=GTA VI (LarpCity)
Comment=Launch GTA VI via LarpCity
Exec=$BIN_DIR/larp-gta6
Icon=gta6
StartupWMClass=larp.exe
Terminal=false
Categories=Game;
StartupNotify=true
EOF

cat > "$APP_DIR/americas-tequila.desktop" <<EOF
[Desktop Entry]
Version=1.0
Type=Application
Name=Americas
Exec=$BIN_DIR/zund-launcher
Icon=gta6
StartupWMClass=tequila.exe
NoDisplay=true
EOF

echo "[4/5] Checking launcher config & runtimes..."
if [ ! -f "$CFG_DIR/runtime-backend" ]; then
  echo "larp" > "$CFG_DIR/runtime-backend"
fi

if [ ! -f "$CFG_DIR/launcher-config.json" ]; then
  GAME_DIR="${GTA6_DIR:-}"
  if [ -z "$GAME_DIR" ] && [ "$NON_INTERACTIVE" -eq 0 ]; then
    read -r -p "Path to GTA VI folder (or press Enter to set later in UI): " GAME_DIR || true
  fi
  python3 -c "
import sys
with open('$REPO_DIR/config/launcher-config.example.json') as f:
    s = f.read()
s = s.replace('__HOME__', '$HOME').replace('__GAME_DIR__', sys.argv[1])
with open('$CFG_DIR/launcher-config.json', 'w') as f:
    f.write(s)
" "$GAME_DIR"
fi

if [ ! -f "$LARP_RUNTIME/Larp/bin/larp.exe" ] && [ "$NON_INTERACTIVE" -eq 0 ]; then
  read -r -p "Download LarpCity v1.4.3 Linux runtime? [y/N]: " dl_larp || true
  if [[ "${dl_larp:-}" =~ ^[Yy]$ ]]; then
    mkdir -p "$LARP_RUNTIME"
    tmp_zip="$(mktemp /tmp/larp-XXXXXX.zip)"
    curl -fSL "https://git.larpcity.xyz/larpcity/larp/releases/download/v1.4.3/larp-v1.4.3-linux-linux-FULL.zip" -o "$tmp_zip"
    unzip -oq "$tmp_zip" -d "$LARP_RUNTIME"
    rm -f "$tmp_zip"
  fi
fi

if [ ! -f "$TEQUILA_RUNTIME/tequila.exe" ] && [ "$NON_INTERACTIVE" -eq 0 ]; then
  read -r -p "Download Tequila v1.1.0 runtime? [y/N]: " dl_teq || true
  if [[ "${dl_teq:-}" =~ ^[Yy]$ ]]; then
    mkdir -p "$TEQUILA_RUNTIME"
    tmp_zip="$(mktemp /tmp/tequila-XXXXXX.zip)"
    curl -fSL "https://github.com/recompdev/tequila/releases/download/v1.1.0/tequila-win64.zip" -o "$tmp_zip"
    unzip -oq "$tmp_zip" -d "$TEQUILA_RUNTIME"
    rm -f "$tmp_zip"
  fi
fi

echo "[5/5] Refreshing desktop & icon caches..."
update-desktop-database "$APP_DIR" 2>/dev/null || true
gtk-update-icon-cache -f -t "$HOME/.local/share/icons/hicolor" 2>/dev/null || true
command -v kbuildsycoca6 >/dev/null 2>&1 && kbuildsycoca6 --noincremental 2>/dev/null || true

if command -v kwriteconfig6 >/dev/null 2>&1 && [ "$NON_INTERACTIVE" -eq 0 ]; then
  read -r -p "Install Zünder pure-black KDE window decoration theme too? [y/N]: " inst_kde || true
  if [[ "${inst_kde:-}" =~ ^[Yy]$ ]]; then
    mkdir -p "$HOME/.local/share/aurorae/themes/Zunder"
    cp -r "$REPO_DIR/aurorae/Zunder/"* "$HOME/.local/share/aurorae/themes/Zunder/"
    kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key plugin org.kde.kwin.aurorae
    kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key library org.kde.kwin.aurorae
    kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key theme "__aurorae__svg__Zunder"
    kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key ButtonsOnLeft "M"
    kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key ButtonsOnRight "IAX"
    qdbus6 org.kde.KWin /KWin reconfigure 2>/dev/null || true
  fi
fi

echo "Done! Launch with: zund-launcher (or from your app menu: Zünder Launcher)."
