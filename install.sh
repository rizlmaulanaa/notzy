#!/usr/bin/env bash
# Install Notzy for the current user (no sudo needed).
#   ./install.sh            copy Notzy into ~/.local/share/notzy/app
#   ./install.sh --dev      link to this folder instead (edits apply at once)
#   ./install.sh --no-shortcut   skip the Meta+N shortcut on KDE Plasma
set -euo pipefail

SRC="$(cd "$(dirname "$0")" && pwd)"
DATA="${XDG_DATA_HOME:-$HOME/.local/share}"
APP_DIR="$DATA/notzy/app"
BIN="$HOME/.local/bin"
DEV=0; SHORTCUT=1
for a in "$@"; do
  case "$a" in
    --dev) DEV=1 ;;
    --no-shortcut) SHORTCUT=0 ;;
    -h|--help) sed -n '2,5p' "$0"; exit 0 ;;
    *) echo "Unknown option: $a" >&2; exit 1 ;;
  esac
done

command -v python3 >/dev/null || { echo "python3 is required." >&2; exit 1; }
if ! python3 -c "import PySide6" 2>/dev/null; then
  echo "PySide6 is missing. Install it with one of:"
  echo "  Arch / CachyOS / Manjaro : sudo pacman -S pyside6"
  echo "  Fedora                   : sudo dnf install python3-pyside6"
  echo "  Debian / Ubuntu (24.04+) : sudo apt install python3-pyside6.qtwidgets python3-pyside6.qtnetwork"
  echo "  Any distro               : pip install --user PySide6"
  exit 1
fi

mkdir -p "$BIN" "$DATA/applications" "$DATA/icons/hicolor/scalable/apps"
if [ "$DEV" = 1 ]; then
  PY="$SRC/notzy.py"
else
  mkdir -p "$APP_DIR"
  install -m 644 "$SRC/notzy.py" "$APP_DIR/notzy.py"
  PY="$APP_DIR/notzy.py"
fi

printf '#!/bin/sh\nexec python3 -I "%s" "$@"\n' "$PY" > "$BIN/notzy"
chmod +x "$BIN/notzy"
install -m 644 "$SRC/notzy.svg" "$DATA/icons/hicolor/scalable/apps/notzy.svg"
sed "s|^Exec=notzy|Exec=$BIN/notzy|" "$SRC/notzy.desktop" > "$DATA/applications/notzy.desktop"

# KDE Plasma: Meta+N opens Notzy
if [ "$SHORTCUT" = 1 ] && command -v kwriteconfig6 >/dev/null; then
  kwriteconfig6 --file kglobalshortcutsrc --group services --group notzy.desktop --key _launch "Meta+N"
  echo "X-KDE-Shortcuts=Meta+N" >> "$DATA/applications/notzy.desktop"
  systemctl --user restart plasma-kglobalaccel.service 2>/dev/null || true
fi

command -v kbuildsycoca6 >/dev/null && kbuildsycoca6 >/dev/null 2>&1 || true
command -v update-desktop-database >/dev/null && update-desktop-database "$DATA/applications" 2>/dev/null || true

echo "Notzy installed. Open it from your app menu or run: notzy"
case ":$PATH:" in *":$BIN:"*) ;; *) echo "Note: add $BIN to your PATH to run 'notzy' from a terminal." ;; esac
