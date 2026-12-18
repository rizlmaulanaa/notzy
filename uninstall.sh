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
if [[ "${1:-}" == "--purge" ]]; then
  rm -rf "$DATA/notzy"
  config="${XDG_CONFIG_HOME:-$HOME/.config}/notzy"
  rm -f "$config/settings.json" "$config/settings.json.bak"
  rmdir "$config" 2>/dev/null || true
fi
command -v kbuildsycoca6 >/dev/null && kbuildsycoca6 >/dev/null 2>&1 || true
echo "Notzy removed."
