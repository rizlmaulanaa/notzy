#!/usr/bin/env bash
# Remove Notzy. Your tabs in ~/.local/share/notzy/session are kept
# unless you pass --purge.
set -euo pipefail
DATA="${XDG_DATA_HOME:-$HOME/.local/share}"
rm -f "$HOME/.local/bin/notzy" "$DATA/applications/notzy.desktop" \
      "$DATA/icons/hicolor/scalable/apps/notzy.svg"
rm -rf "$DATA/notzy/app"
if command -v kwriteconfig6 >/dev/null; then
  kwriteconfig6 --file kglobalshortcutsrc --group services --group notzy.desktop --key _launch --delete
fi
[ "${1:-}" = "--purge" ] && rm -rf "$DATA/notzy"
command -v kbuildsycoca6 >/dev/null && kbuildsycoca6 >/dev/null 2>&1 || true
echo "Notzy removed."
