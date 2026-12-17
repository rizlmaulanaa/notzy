# Notzy — Windows Notepad for Linux, with tabs and auto-save

[![Python](https://img.shields.io/badge/python-3.10+-blue?logo=python)](https://python.org)
[![Qt](https://img.shields.io/badge/Qt-PySide6-41CD52?logo=qt)](https://doc.qt.io/qtforpython-6/)
[![Platform](https://img.shields.io/badge/platform-Linux-FCC624?logo=linux&logoColor=black)](#requirements)
[![KDE Plasma](https://img.shields.io/badge/KDE-Plasma_6-1D99F3?logo=kde)](https://kde.org/plasma-desktop/)
[![License](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

> **A Windows 11 Notepad alternative for Linux.** Tabs, a session that is saved as you type, and unsaved text that is still there after you close the window, log out or reboot. One Python file, no account, no cloud. Looks at home on KDE Plasma with a translucent, blurred background.

![Notzy, a Windows-style notepad for Linux, with tabs and a translucent blurred background on KDE Plasma](docs/screenshot.png)

**Contents:** [Why Notzy](#why-notzy) · [Features](#features) · [Requirements](#requirements) · [Installation](#installation) · [Usage](#usage) · [Keyboard shortcuts](#keyboard-shortcuts) · [Where your text is stored](#where-your-text-is-stored) · [Blur on KDE Plasma](#blur-on-kde-plasma) · [FAQ](#faq) · [License](#license)

---

## Why Notzy

Windows 11 Notepad does one thing most Linux text editors don't: you can type in an untitled tab, close Notepad, and your text is still there next time. No "Save changes?" dialog, no lost notes.

Notzy brings that behaviour to Linux:

- Type, close the window, open it again: every tab comes back, **saved or not**.
- Cursor position, scroll position, font, zoom and window size are restored too.
- It only asks "Save changes?" when you close **one tab** with unsaved work, the same as Notepad.

If you are moving from Windows to Linux and miss Notepad, or you want a quick scratchpad that never loses what you type, Notzy is for you.

---

## Features

- **Tabs** with an inline `+` button right after the last tab; drag to reorder; `•` marks unsaved tabs
- **Auto-save session**: every tab is written to disk less than a second after you stop typing
- **Never asks on exit**: closing the window keeps everything for next time
- **Find and replace** (match case, whole word, wrap around), **Go to line**
- **Time/Date** insert with `F5`, word wrap, zoom with `Ctrl` + scroll
- **Status bar**: line and column, character count, zoom, line endings (`CRLF` / `LF`), encoding
- **Keeps Windows files intact**: `CRLF` line endings and `UTF-8 BOM` / ANSI encodings are preserved on save
- **Quick buttons** for undo, redo, save and save as, next to the tabs
- **Translucent, blurred background** with adjustable opacity (works with KDE Plasma blur)
- **Single instance**: opening a file while Notzy runs adds a tab to the open window
- **Drag and drop** files onto the window
- **English and Bahasa Indonesia** interface, switchable at runtime
- **Single Python file**, PySide6 only, no telemetry

---

## Requirements

- Linux with Python **3.10+**
- **PySide6** (Qt 6 for Python)
- Any desktop works. KDE Plasma 6 gets the extras: `Meta+N` shortcut and window blur

Install PySide6:

```bash
sudo pacman -S pyside6                      # Arch, CachyOS, Manjaro, EndeavourOS
sudo dnf install python3-pyside6            # Fedora
sudo apt install python3-pyside6.qtwidgets python3-pyside6.qtnetwork   # Debian 13, Ubuntu 24.04+
pip install --user PySide6                  # any distro
```

---

## Installation

```bash
git clone https://github.com/rizlmaulanaa/notzy.git
cd notzy
./install.sh
```

No `sudo` needed. The installer puts everything in your home folder:

```
~/.local/bin/notzy                                   launcher
~/.local/share/notzy/app/notzy.py                    the app
~/.local/share/applications/notzy.desktop            app menu entry
~/.local/share/icons/hicolor/scalable/apps/notzy.svg icon
```

Options:

```
./install.sh                 copy Notzy into ~/.local/share/notzy/app
./install.sh --dev           run straight from the cloned folder (edits apply at once)
./install.sh --no-shortcut   do not bind Meta+N on KDE Plasma
```

Run without installing:

```bash
python3 notzy.py
```

### Uninstall

```bash
./uninstall.sh            # removes the app, keeps your tabs
./uninstall.sh --purge    # also deletes your saved tabs
```

---

## Usage

```bash
notzy                     # open Notzy (restores your last session)
notzy notes.txt todo.md   # open files as tabs
```

On KDE Plasma, press **`Meta+N`** (Windows key + N) to open Notzy from anywhere.

### Keyboard shortcuts

Same shortcuts as Windows Notepad:

```
Ctrl+N            new tab              Ctrl+F            find
Ctrl+O            open                 F3 / Shift+F3     find next / previous
Ctrl+S            save                 Ctrl+H            replace
Ctrl+Shift+S      save as              Ctrl+G            go to line
Ctrl+Alt+S        save all             F5                insert time/date
Ctrl+W            close tab            Ctrl+A            select all
Ctrl+Tab          next tab             Ctrl+Z / Ctrl+Y   undo / redo
Ctrl+Shift+Tab    previous tab         Ctrl+ + / - / 0   zoom in / out / reset
Alt+Z             word wrap            Ctrl+Q            exit
```

### View menu

- **Translucent background**: turn the see-through background on or off
- **Background opacity…**: slider from 10% (glass) to 100% (solid), with live preview
- **Language**: English or Bahasa Indonesia
- **Status bar**, **Word wrap**, **Zoom**

---

## Where your text is stored

```
~/.local/share/notzy/session/session.json    open tabs, settings, window size
~/.local/share/notzy/session/<tab-id>.txt    text of untitled or unsaved tabs
```

Files are written atomically, so a crash or power cut does not leave a half-written note. Tabs that are saved and unchanged are read back from the original file instead of being duplicated. Nothing leaves your computer.

---

## Blur on KDE Plasma

Notzy draws a translucent background. The blur behind it comes from KWin:

- Plasma's built-in **Blur** desktop effect blurs it when it is enabled.
- With [Better Blur DX](https://github.com/xarblu/kwin-effects-better-blur-dx), add `notzy` to its window class list for forced blur.

On other desktops, Notzy stays translucent without blur, or you can turn translucency off in **View**.

---

## FAQ

**Is this the real Microsoft Notepad?**
No. Notzy is an independent, open-source app that works like Windows 11 Notepad. It is not affiliated with Microsoft.

**Does it work on GNOME, XFCE, Cinnamon?**
Yes. Anything that runs Qt 6 apps. The `Meta+N` shortcut is set up automatically only on KDE Plasma; elsewhere, bind `notzy` in your desktop's keyboard settings.

**Wayland or X11?**
Both.

**How is it different from Kate, gedit or Notepad++ (Wine)?**
Notzy is deliberately small and restores unsaved untitled tabs without asking. It is a scratchpad first, not an IDE.

---

## License

[MIT](LICENSE)

---

**Keywords:** windows notepad for linux, notepad alternative linux, windows 11 notepad linux, notepad with tabs linux, text editor auto save unsaved tabs, notepad that remembers text, scratchpad linux, kde plasma notepad, qt text editor, pyside6 notepad, notepad++ alternative linux, simple text editor linux
