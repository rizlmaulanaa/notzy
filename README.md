# Notzy 1.3

A lightweight text editor for Linux built with C++17 and Qt 6 Widgets. Open a tab, jot something down, and close the window. By default, Notzy brings your drafts back the next time you open it, even if you never chose a filename.

![Notzy with tabs and a translucent editor on KDE Plasma](docs/screenshot.png)

## Features

- By default, draft titles use the first two words of the first nonblank line, up to 14 characters including the ellipsis. Hover for a longer preview. Save As suggests a filename based on the original line. A dot marks unsaved changes.
- Right-click a tab to pin, duplicate, save, copy its path, open its folder or close a group of tabs. Middle-click closes one tab.
- Drag tabs to reorder them. Pinned tabs stay at the front and are excluded from group closes. Cancelling a close prompt keeps the group open.
- Restore the active tab first and load the others when you select them.
- Keep your font, zoom, cursor position, scroll position and window size between sessions.
- Search across open tabs, including drafts that have not been loaded yet. Press Enter or double-click a result to open its first match.
- Find and replace with case matching, whole words, optional wraparound and selection limits. Jump to a line or insert the current time and date.
- Open files from the terminal, your file manager or by dropping them onto the window. Later launches forward files to the running instance.
- Use UTF-8 with or without BOM, UTF-16 LE/BE with BOM, Windows-1252 or Latin-1. The status bar shows the detected encoding and line endings.
- Adjust background opacity, switch word wrap and the status bar on or off, and choose English or Bahasa Indonesia.

## Inline formatting

Type a pair of markers around text, or select text and choose a format from **Edit**.

| Style | Shortcut | Example |
| --- | --- | --- |
| Bold | `Ctrl+B` | `*important*` |
| Italic | `Ctrl+I` | `_example_` |
| Underline | `Ctrl+U` | `++Friday++` |
| Inline code | `Ctrl+E` | `'ls'` or `'git status'` |

Single quotes display commands in a monospace font with a shaded background. Commands are never executed. Other markers inside the quotes are literal. Apostrophes in words like `don't` stay unchanged.

With no selection, a shortcut inserts a pair of markers. Type your text and press the same shortcut to move past the closing marker. On selected text the shortcut toggles the markers for each line.

The markers remain visible and are part of the plain text you copy, search and save. To turn off previews and shortcuts, uncheck **Inline formatting** under **View → Settings → Editor**. This leaves the document unchanged.

## Settings

Choose **View → Settings** or press **Ctrl+,**. Notzy builds the settings page only when you open it and releases it when you return to the editor. Choose **Apply** to save changes. The back arrow, **Cancel** and **Esc** discard pending changes.

- **Appearance and font** — Choose System, Light or Dark, change the language, adjust transparency and preview the editor font. Changing the font resets tab zoom.
- **Editor** — Set word wrap, status bar visibility, automatic draft titles, title limits, tab width in spaces, left padding and the delay before saving local drafts. Tab width affects how tab characters look and leaves the text intact.
- **Startup** — Keep the previous window size and position or set a fixed starting size. The fallback is 887 × 505 pixels, constrained by the available screen. Startup changes take effect on the next launch.
- **Privacy** — Choose whether to keep recent paths or clear history when applying changes.
- **About Notzy** — Check the app and Qt versions and expand the keyboard shortcut list.

Turn off **Restore previous session** to start with a blank tab. Unsaved drafts stay on disk. Choose **File → Restore drafts** to bring them back, or reopen a file to resume its unsaved edits. Clean files are left closed. Re-enabling session restore brings back retained drafts at the next launch. Recovery may show drafts immediately if the index is damaged.

**Reset to defaults** fills the form with the original preferences. Apply to confirm or cancel to keep your current preferences. Resetting leaves draft files intact.

## Build and install

Install a C++17 compiler, GNU Make, pkg-config and Qt 6 development files for Widgets and Concurrent. The editor runs without Python or PySide6. The upgrade helper for the former side-by-side preview and the integration tests use Python 3's standard library.

On Arch Linux or CachyOS run

```sh
sudo pacman -S --needed base-devel qt6-base git
```

On Debian or Ubuntu run

```sh
sudo apt install build-essential pkg-config qt6-base-dev git
```

Then install under your own account.

```sh
git clone https://github.com/rizlmaulanaa/notzy.git
cd notzy
./install.sh
```

Run `notzy` or open **Notzy** from your application menu. If the shell cannot find it, add `~/.local/bin` to your PATH. On KDE Plasma 6 the installer registers **Meta+N** when `kwriteconfig6` is available. Use `./install.sh --no-shortcut` to skip registration.

To try a local build without installing, run `make -j2` followed by `./build/notzy`. For development, `./install.sh --dev` links the launcher to that build.

## Upgrading from Python or the preview

Close both editors before running `./install.sh` from the updated checkout. The C++ application now uses the original `notzy` command, desktop entry and session directory. It reads the previous Python session directly.

If you also used the former `notzy-native` preview, the installer merges the two sessions. Identical copies of the same tab appear once. Different drafts are kept separately. If both versions refer to the same file, the extra draft opens without a filename to avoid accidental overwrites. The installer saves the original directories under `~/.local/share/notzy/before-merge-*` and removes the preview launcher and menu entry. These backups can contain private text.

## Usage

```sh
notzy
notzy notes.txt todo.md
```

| Shortcut | Action |
| --- | --- |
| Ctrl+, | Open Settings |
| Ctrl+N or Ctrl+T | New tab |
| Ctrl+O | Open files |
| Ctrl+Shift+D | Duplicate as a new unsaved draft |
| Ctrl+Shift+T | Reopen the last closed tab |
| Ctrl+1 through Ctrl+8 / Ctrl+9 | Select a numbered tab / select the last tab |
| Ctrl+Shift+F | Search all tabs |
| Ctrl+S / Ctrl+Shift+S / Ctrl+Alt+S | Save / Save As / Save All |
| Ctrl+W / Ctrl+Q | Close tab / quit |
| Ctrl+Tab / Ctrl+Shift+Tab | Next / previous tab |
| Ctrl+Z / Ctrl+Y | Undo / redo |
| Ctrl+F / Ctrl+H | Find / replace |
| F3 / Shift+F3 | Find next / previous |
| Ctrl+G / F5 | Go to line / insert time and date |
| Ctrl plus mouse wheel | Zoom in or out |
| Ctrl+0 / Alt+Z | Reset zoom / toggle word wrap |

Select text before pressing Ctrl+F or Ctrl+H, then check **In selection** to limit matches and replacements. The counter shows a + when scanning stops early on a large document. Up to 1,000 matches are highlighted. All-tab search is case-insensitive.

Under **View**, adjust background opacity, turn translucency off or request **Always on top**. Window managers may ignore the latter, particularly on Wayland. On KDE Plasma the compositor controls blur. Other desktops may display transparency without blur.

## History and privacy

- **View → Use first line for draft titles** also controls Save As suggestions. When enabled, the session index caches a longer preview for inactive tabs. Turn it off to hide draft text in tab and window titles.
- **File → Recent files** keeps up to 20 local paths. Use **Clear history** to empty it or turn off **Remember recent files** to clear it and stop tracking. Open tabs still retain their paths for session recovery.
- **Reopen closed tab** keeps up to 10 tabs in memory until you quit. Discarded edits share an 8 MiB text budget. Drafts larger than the budget cannot be reopened after discarding. Clean files are reread from disk.

## Session storage and recovery

Notzy 1.3 automatically imports earlier preferences and saved window geometry from the session index. It stores preferences in `$XDG_CONFIG_HOME/notzy/settings.json`, normally `~/.config/notzy/settings.json`, with a second copy in `settings.json.bak`. Recent paths and draft contents stay in the session directory.

Notzy keeps session files in `$XDG_DATA_HOME/notzy/session`, normally `~/.local/share/notzy/session`.

| File | Contents |
| --- | --- |
| `session.json` | Tab order, file paths, editor state, retained drafts and recent paths |
| `session.json.bak` | A second copy of the session index |
| `<tab-id>.txt` | Plain-text snapshot of an untitled or edited tab |

Changed drafts are queued for background writing after 800 ms of inactivity by default. Settings allows 250–5,000 ms. A second timer requests a snapshot after five seconds of continuous editing. Closing the window waits for pending writes. Closing an individual modified tab prompts you to save or discard it.

Autosave writes local drafts. Explicit saves use atomic file replacement and check for external changes. Notzy tries the backup index and recovers readable unlisted drafts if the index is damaged. The backup index points to the same draft files. It cannot restore deleted drafts or edits made after the last successful snapshot.

## Tests and packaging

```sh
make test
make package
```

Tests use Qt's offscreen platform and temporary profiles. They cover settings migration, reset, blank startup, draft restoration, tab shortcuts, bulk close cancellation, search, history, privacy preferences, editing, encodings, interrupted saves, session recovery, upgrades, window size, deferred loading and file forwarding. The package under `build/` includes the executable, installer, upgrade helper, desktop entry, icon and license. It requires a compatible Linux architecture and Qt runtime.

## Uninstall

Run `./uninstall.sh` to remove the launcher, desktop entry and icon while keeping settings and sessions. **`./uninstall.sh --purge` permanently removes all Notzy data, including drafts and migration backups.**

## License

[MIT](LICENSE). Notzy is independent of Microsoft.
