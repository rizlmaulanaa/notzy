#!/usr/bin/env bash
# Install Notzy for the current user.
#   ./install.sh                 install the C++ application
#   ./install.sh --dev           link to the local build
#   ./install.sh --no-shortcut   skip the KDE Meta+N binding
set -euo pipefail
src="$(cd "$(dirname "$0")" && pwd)"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
bin="$HOME/.local/bin"
dev=0
shortcut=1
for opt in "$@"; do
    case "$opt" in
        --dev) dev=1 ;;
        --no-shortcut) shortcut=0 ;;
        --help|-h) sed -n '2,5p' "$0"; exit 0 ;;
        *) echo "Unknown option: $opt" >&2; exit 1 ;;
    esac
done
if [[ -f "$src/Makefile" ]]; then
    make -C "$src" -j2 all
fi
app="$src/build/notzy"
[[ -x "$app" ]] || { echo "Missing executable: $app" >&2; exit 1; }
icons="$data/icons/hicolor/scalable/apps"
install -d "$bin" "$data/applications" "$icons"
stage="$(mktemp -d "$bin/.notzy.XXXXXXXX")"
trap 'rm -rf "$stage"' EXIT
if ((dev)); then
    ln -s "$app" "$stage/notzy"
else
    install -m755 "$app" "$stage/notzy"
fi
if [[ -d "$data/notzy-native/session" ]]; then
    python3 "$src/tools/upgrade.py"
fi
mv -fT "$stage/notzy" "$bin/notzy"
install -m644 "$src/notzy.svg" "$stage/notzy.svg"
mv -fT "$stage/notzy.svg" "$icons/notzy.svg"
desktop="$data/applications/notzy.desktop"
awk -v exe="$bin/notzy" '/^Exec=/{print "Exec=\"" exe "\" %F";next}1' "$src/notzy.desktop" > "$stage/notzy.desktop"
if ((shortcut)) && command -v kwriteconfig6 >/dev/null; then
    kwriteconfig6 --file kglobalshortcutsrc --group services --group notzy.desktop --key _launch "Meta+N"
    echo "X-KDE-Shortcuts=Meta+N" >> "$stage/notzy.desktop"
fi
mv -fT "$stage/notzy.desktop" "$desktop"
# Retire only the launchers and icon installed by the preview.
if [[ -f "$data/applications/notzy-native.desktop" ]] &&
   grep -qx 'Name=Notzy Native' "$data/applications/notzy-native.desktop"; then
    rm -f "$bin/notzy-native" "$data/applications/notzy-native.desktop" "$icons/notzy-native.svg"
fi
if [[ -f "$data/notzy/app/notzy.py" ]]; then
    mv --backup=numbered "$data/notzy/app/notzy.py" "$data/notzy/previous-notzy.py.bak"
fi
command -v kbuildsycoca6 >/dev/null && kbuildsycoca6 >/dev/null 2>&1 || true
command -v update-desktop-database >/dev/null && update-desktop-database "$data/applications" || true
echo "Installed $bin/notzy"
