#!/usr/bin/env python3
"""Notzy: a tabbed, Notepad-style text editor with an always-saved session.

Every tab, saved or not, is written to ~/.local/share/notzy/session and comes
back when Notzy starts again. Closing the window never asks to save.
"""
import hashlib
import json
import os
import sys
import uuid
from datetime import datetime
from pathlib import Path

from PySide6.QtCore import Qt, QTimer, QByteArray, QSize
from PySide6.QtGui import (QAction, QFont, QKeySequence, QTextCursor,
                           QTextDocument, QIcon, QActionGroup)
from PySide6.QtNetwork import QLocalServer, QLocalSocket
from PySide6.QtWidgets import (QApplication, QMainWindow, QTabBar,
                               QStackedWidget, QPlainTextEdit, QFileDialog,
                               QMessageBox, QLabel, QWidget, QHBoxLayout,
                               QLineEdit, QToolButton, QCheckBox,
                               QInputDialog, QFontDialog, QVBoxLayout,
                               QSizePolicy, QDialog, QSlider,
                               QDialogButtonBox)

APP = "notzy"
DATA = Path(os.environ.get("XDG_DATA_HOME", Path.home() / ".local/share")) / APP
SESSION = DATA / "session"
SESSION_FILE = SESSION / "session.json"
# one instance per data folder, so a separate XDG_DATA_HOME gets its own window
SOCKET_NAME = f"{APP}-{os.getuid()}-{hashlib.sha1(str(DATA).encode()).hexdigest()[:8]}"

# ---------------------------------------------------------------- i18n
STRINGS = {
    "en": {
        "untitled": "Untitled", "file": "&File", "edit": "&Edit", "view": "&View",
        "new_tab": "New tab", "open": "Open…", "save": "Save", "save_as": "Save as…",
        "save_all": "Save all", "close_tab": "Close tab", "exit": "Exit",
        "undo": "Undo", "redo": "Redo", "cut": "Cut", "copy": "Copy", "paste": "Paste",
        "delete": "Delete", "find": "Find…", "find_next": "Find next",
        "find_prev": "Find previous", "replace": "Replace…", "goto": "Go to line…",
        "select_all": "Select all", "datetime": "Time/Date", "font": "Font…",
        "zoom_in": "Zoom in", "zoom_out": "Zoom out", "zoom_reset": "Restore default zoom",
        "statusbar": "Status bar", "wrap": "Word wrap", "translucent": "Translucent background", "opacity": "Background opacity…", "opacity_lbl": "Opacity: {0}%",
        "language": "Language", "find_ph": "Find", "replace_ph": "Replace with",
        "match_case": "Match case", "whole_word": "Whole word", "replace_one": "Replace",
        "replace_all": "Replace all", "not_found": 'Cannot find "{0}"', "replaced": "{0} replaced",
        "line_no": "Line number:", "ln_col": "Ln {0}, Col {1}", "chars": "{0} characters",
        "sel_chars": "{0} of {1} characters", "ask_save": "Do you want to save changes to {0}?",
        "cant_open": "Cannot open {0}:\n{1}", "cant_save": "Cannot save {0}:\n{1}",
        "text_files": "Text files (*.txt);;All files (*)", "new_tab_tip": "New tab (Ctrl+N)",
    },
    "id": {
        "untitled": "Tanpa judul", "file": "&File", "edit": "&Edit", "view": "&Tampilan",
        "new_tab": "Tab baru", "open": "Buka…", "save": "Simpan", "save_as": "Simpan sebagai…",
        "save_all": "Simpan semua", "close_tab": "Tutup tab", "exit": "Keluar",
        "undo": "Urungkan", "redo": "Ulangi", "cut": "Potong", "copy": "Salin", "paste": "Tempel",
        "delete": "Hapus", "find": "Cari…", "find_next": "Cari berikutnya",
        "find_prev": "Cari sebelumnya", "replace": "Ganti…", "goto": "Pergi ke baris…",
        "select_all": "Pilih semua", "datetime": "Waktu/Tanggal", "font": "Font…",
        "zoom_in": "Perbesar", "zoom_out": "Perkecil", "zoom_reset": "Kembalikan zoom",
        "statusbar": "Status bar", "wrap": "Bungkus kata", "translucent": "Latar transparan", "opacity": "Opasitas latar…", "opacity_lbl": "Opasitas: {0}%",
        "language": "Bahasa", "find_ph": "Cari", "replace_ph": "Ganti dengan",
        "match_case": "Huruf besar/kecil", "whole_word": "Seluruh kata", "replace_one": "Ganti",
        "replace_all": "Ganti semua", "not_found": '"{0}" tidak ditemukan', "replaced": "{0} diganti",
        "line_no": "Nomor baris:", "ln_col": "Brs {0}, Kol {1}", "chars": "{0} karakter",
        "sel_chars": "{0} dari {1} karakter", "ask_save": "Simpan perubahan pada {0}?",
        "cant_open": "Tidak bisa membuka {0}:\n{1}", "cant_save": "Gagal menyimpan {0}:\n{1}",
        "text_files": "Teks (*.txt);;Semua file (*)", "new_tab_tip": "Tab baru (Ctrl+N)",
    },
}
LANG_NAMES = {"en": "English", "id": "Bahasa Indonesia"}
LANG = "en"


def T(key, *args):
    s = STRINGS.get(LANG, STRINGS["en"]).get(key) or STRINGS["en"][key]
    return s.format(*args) if args else s


# ---------------------------------------------------------------- helpers
def write_atomic(path: Path, data: str):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(data, encoding="utf-8", newline="")
    os.replace(tmp, path)


def read_text_file(path: Path):
    """Return (text with \\n, codec, line ending, encoding label)."""
    raw = path.read_bytes()
    first = "utf-8-sig" if raw.startswith(b"\xef\xbb\xbf") else "utf-8"
    for enc in (first, "cp1252", "latin-1"):
        try:
            text = raw.decode(enc)
            break
        except UnicodeDecodeError:
            continue
    eol = "CRLF" if "\r\n" in text else "LF"
    text = text.replace("\r\n", "\n").replace("\r", "\n")
    label = {"utf-8": "UTF-8", "utf-8-sig": "UTF-8 BOM", "cp1252": "ANSI", "latin-1": "Latin-1"}[enc]
    return text, enc, eol, label


def icon(*names):
    for n in names:
        i = QIcon.fromTheme(n)
        if not i.isNull():
            return i
    return QIcon()


# ---------------------------------------------------------------- widgets
class Editor(QPlainTextEdit):
    def __init__(self, win, tab_id=None):
        super().__init__()
        self.win = win
        self.tab_id = tab_id or uuid.uuid4().hex
        self.path: Path | None = None
        self.encoding = "utf-8"
        self.enc_label = "UTF-8"
        self.eol = "LF"
        self.zoom = 0
        self.setFrameShape(QPlainTextEdit.NoFrame)
        self.setTabStopDistance(4 * self.fontMetrics().horizontalAdvance(" "))

    def title(self):
        return self.path.name if self.path else T("untitled")

    def dirty(self):
        return self.document().isModified() and (self.path is not None or self.toPlainText() != "")

    def wheelEvent(self, e):
        if e.modifiers() & Qt.ControlModifier:
            self.win.zoom(1 if e.angleDelta().y() > 0 else -1)
        else:
            super().wheelEvent(e)


class FindBar(QWidget):
    def __init__(self, win):
        super().__init__()
        self.setObjectName("findbar")
        self.win = win
        lay = QVBoxLayout(self)
        lay.setContentsMargins(8, 4, 8, 4)
        row1, row2 = QHBoxLayout(), QHBoxLayout()
        self.find = QLineEdit()
        self.repl = QLineEdit()
        self.case = QCheckBox()
        self.whole = QCheckBox()
        prev = QToolButton(icon=icon("go-up"), autoRaise=True)
        nxt = QToolButton(icon=icon("go-down"), autoRaise=True)
        close = QToolButton(icon=icon("window-close"), autoRaise=True)
        prev.clicked.connect(lambda: win.find_next(backward=True))
        nxt.clicked.connect(lambda: win.find_next())
        close.clicked.connect(self.hide_bar)
        self.find.returnPressed.connect(lambda: win.find_next())
        self.rb, self.rab = QToolButton(), QToolButton()
        self.rb.clicked.connect(win.replace_one)
        self.rab.clicked.connect(win.replace_all)
        for w in (self.find, prev, nxt, self.case, self.whole, close):
            row1.addWidget(w)
        for w in (self.repl, self.rb, self.rab):
            row2.addWidget(w)
        row2.addStretch()
        lay.addLayout(row1)
        lay.addLayout(row2)
        self.repl_widgets = (self.repl, self.rb, self.rab)
        self.retranslate()
        self.hide()

    def retranslate(self):
        self.find.setPlaceholderText(T("find_ph"))
        self.repl.setPlaceholderText(T("replace_ph"))
        self.case.setText(T("match_case"))
        self.whole.setText(T("whole_word"))
        self.rb.setText(T("replace_one"))
        self.rab.setText(T("replace_all"))

    def show_bar(self, replace=False):
        for w in self.repl_widgets:
            w.setVisible(replace)
        ed = self.win.editor()
        if ed and ed.textCursor().hasSelection():
            self.find.setText(ed.textCursor().selectedText())
        self.show()
        self.find.setFocus()
        self.find.selectAll()

    def hide_bar(self):
        self.hide()
        if self.win.editor():
            self.win.editor().setFocus()

    def keyPressEvent(self, e):
        if e.key() == Qt.Key_Escape:
            self.hide_bar()
        else:
            super().keyPressEvent(e)


TRANSLUCENT_QSS = """
QMainWindow {{ background: transparent; }}
QWidget#central {{ background: rgba(24, 26, 30, {a}); }}
QPlainTextEdit {{ background: transparent; }}
QPlainTextEdit > QWidget {{ background: transparent; }}
QTabBar, QWidget#findbar {{ background: transparent; }}
QTabBar::tab {{ background: transparent; padding: 6px 14px; border: none;
               border-radius: 6px; margin: 4px 2px; }}
QTabBar::tab:selected {{ background: rgba(255, 255, 255, 28); }}
QTabBar::tab:hover:!selected {{ background: rgba(255, 255, 255, 14); }}
QStatusBar {{ background: rgba(24, 26, 30, {a}); }}
QMenuBar {{ background: rgba(24, 26, 30, {a}); }}
""" + "{sep}"

# thin lines + a soft shadow between menu, tabs, text and status bar
SEPARATOR_QSS = """
QMenuBar { border-bottom: 1px solid rgba(255, 255, 255, 22); }
QWidget#tabrow { border-bottom: 1px solid rgba(0, 0, 0, 90); background: rgba(0, 0, 0, 28); }
QWidget#shadow { background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                 stop:0 rgba(0, 0, 0, 70), stop:1 rgba(0, 0, 0, 0)); }
QStatusBar { border-top: 1px solid rgba(255, 255, 255, 22); }
QWidget#findbar { border-top: 1px solid rgba(255, 255, 255, 22); }
QPlainTextEdit {{ padding-left: 6px; }}
"""


class Window(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("Notzy")
        self.setWindowIcon(icon("notzy", "accessories-text-editor"))
        self.resize(900, 620)
        self.font_ = QFont("Noto Sans Mono", 11)
        self.word_wrap = True
        self.translucent = True
        self.opacity = 55  # percent, how solid the background is
        self.show_status = True

        # tab row: tabs, then the + right after the last tab
        self.tabbar = QTabBar(documentMode=True, tabsClosable=True, movable=True,
                              expanding=False, elideMode=Qt.ElideRight)
        self.tabbar.setSizePolicy(QSizePolicy.Maximum, QSizePolicy.Fixed)
        self.tabbar.tabCloseRequested.connect(self.close_tab)
        self.tabbar.currentChanged.connect(self.on_tab_changed)
        self.plus = QToolButton(icon=icon("list-add", "tab-new"), autoRaise=True)
        self.plus.clicked.connect(lambda: self.new_tab())
        tabrow = QWidget(objectName="tabrow")
        tl = QHBoxLayout(tabrow)
        tl.setContentsMargins(4, 0, 4, 0)
        tl.setSpacing(2)
        tl.addWidget(self.tabbar)
        tl.addWidget(self.plus)
        tl.addStretch()
        self.quickbar = QHBoxLayout()
        self.quickbar.setSpacing(0)
        tl.addLayout(self.quickbar)

        self.stack = QStackedWidget()
        self.findbar = FindBar(self)
        central = QWidget(objectName="central")
        lay = QVBoxLayout(central)
        lay.setContentsMargins(0, 0, 0, 0)
        lay.setSpacing(0)
        lay.addWidget(tabrow)
        shadow = QWidget(objectName="shadow")
        shadow.setFixedHeight(6)
        shadow.setAttribute(Qt.WA_StyledBackground)
        tabrow.setAttribute(Qt.WA_StyledBackground)
        shadow.setAttribute(Qt.WA_TransparentForMouseEvents)
        self.stack_box = QWidget()
        sb = QVBoxLayout(self.stack_box)
        sb.setContentsMargins(0, 0, 0, 0)
        sb.addWidget(self.stack)
        lay.addWidget(self.stack_box)
        shadow.setParent(self.stack_box)
        self.shadow = shadow
        lay.addWidget(self.findbar)
        self.setCentralWidget(central)

        self.st_pos, self.st_chars, self.st_zoom, self.st_eol, self.st_enc = (QLabel() for _ in range(5))
        for w in (self.st_pos, self.st_chars):
            w.setContentsMargins(8, 0, 8, 0)
            self.statusBar().addWidget(w)
        for w in (self.st_zoom, self.st_eol, self.st_enc):
            w.setContentsMargins(12, 0, 12, 0)
            self.statusBar().addPermanentWidget(w)

        self.autosave = QTimer(singleShot=True, interval=800, timeout=self.save_session)
        self.setAcceptDrops(True)
        self.load_session()
        self.build_menus()
        self.apply_translucency()
        self.statusBar().setVisible(self.show_status)
        if self.tabbar.count() == 0:
            self.new_tab()

    def resizeEvent(self, e):
        super().resizeEvent(e)
        self.shadow.setGeometry(0, 0, self.stack_box.width(), 6)
        self.shadow.raise_()

    # ------------------------------------------------ look
    def apply_translucency(self):
        self.setAttribute(Qt.WA_TranslucentBackground, self.translucent)
        sep = SEPARATOR_QSS.replace("{{", "{").replace("}}", "}")
        if self.translucent:
            qss = TRANSLUCENT_QSS.replace("{sep}", "").format(a=round(self.opacity * 255 / 100)) + sep
        else:
            qss = sep
        self.setStyleSheet(qss)

    # ------------------------------------------------ menus + toolbar
    def act(self, menu, key, slot, shortcut=None, checkable=False, checked=False, ico=None):
        a = QAction(T(key), self, checkable=checkable)
        if ico:
            a.setIcon(icon(*ico))
        if checkable:
            a.setChecked(checked)
        if shortcut:
            a.setShortcuts(shortcut if isinstance(shortcut, list) else [QKeySequence(shortcut)])
        a.triggered.connect(slot)
        if menu is not None:
            menu.addAction(a)
        return a

    def build_menus(self):
        mb = self.menuBar()
        mb.clear()
        for a in getattr(self, "_extra_actions", []):
            self.removeAction(a)
        ed = lambda m: (lambda: getattr(self.editor(), m)())

        f = mb.addMenu(T("file"))
        self.act(f, "new_tab", lambda: self.new_tab(), "Ctrl+N", ico=("tab-new",))
        self.act(f, "open", self.open_dialog, "Ctrl+O", ico=("document-open",))
        f.addSeparator()
        a_save = self.act(f, "save", lambda: self.save(), "Ctrl+S", ico=("document-save",))
        a_saveas = self.act(f, "save_as", lambda: self.save(as_=True), "Ctrl+Shift+S", ico=("document-save-as",))
        self.act(f, "save_all", self.save_all, "Ctrl+Alt+S", ico=("document-save-all",))
        f.addSeparator()
        self.act(f, "close_tab", lambda: self.close_tab(self.tabbar.currentIndex()), "Ctrl+W")
        self.act(f, "exit", self.close, "Ctrl+Q", ico=("application-exit",))

        e = mb.addMenu(T("edit"))
        a_undo = self.act(e, "undo", ed("undo"), "Ctrl+Z", ico=("edit-undo",))
        a_redo = self.act(e, "redo", ed("redo"), [QKeySequence("Ctrl+Y"), QKeySequence("Ctrl+Shift+Z")], ico=("edit-redo",))
        e.addSeparator()
        self.act(e, "cut", ed("cut"), "Ctrl+X", ico=("edit-cut",))
        self.act(e, "copy", ed("copy"), "Ctrl+C", ico=("edit-copy",))
        self.act(e, "paste", ed("paste"), "Ctrl+V", ico=("edit-paste",))
        self.act(e, "delete", lambda: self.editor().textCursor().deleteChar(), "Del")
        e.addSeparator()
        self.act(e, "find", lambda: self.findbar.show_bar(), "Ctrl+F", ico=("edit-find",))
        self.act(e, "find_next", lambda: self.find_next(), "F3")
        self.act(e, "find_prev", lambda: self.find_next(backward=True), "Shift+F3")
        self.act(e, "replace", lambda: self.findbar.show_bar(replace=True), "Ctrl+H", ico=("edit-find-replace",))
        self.act(e, "goto", self.goto_line, "Ctrl+G")
        e.addSeparator()
        self.act(e, "select_all", ed("selectAll"), "Ctrl+A")
        self.act(e, "datetime", self.insert_datetime, "F5")
        e.addSeparator()
        self.act(e, "font", self.choose_font, ico=("preferences-desktop-font",))

        v = mb.addMenu(T("view"))
        self.act(v, "zoom_in", lambda: self.zoom(1), [QKeySequence("Ctrl++"), QKeySequence("Ctrl+=")], ico=("zoom-in",))
        self.act(v, "zoom_out", lambda: self.zoom(-1), "Ctrl+-", ico=("zoom-out",))
        self.act(v, "zoom_reset", lambda: self.zoom(0, reset=True), "Ctrl+0", ico=("zoom-original",))
        v.addSeparator()
        self.act(v, "statusbar", self.toggle_status, checkable=True, checked=self.show_status)
        self.act(v, "wrap", self.toggle_wrap, "Alt+Z", checkable=True, checked=self.word_wrap)
        self.act(v, "translucent", self.toggle_translucent, checkable=True, checked=self.translucent)
        self.act(v, "opacity", self.choose_opacity, ico=("preferences-desktop-effects",))
        v.addSeparator()
        lm = v.addMenu(icon("preferences-desktop-locale"), T("language"))
        grp = QActionGroup(self)
        for code, name in LANG_NAMES.items():
            a = QAction(name, self, checkable=True, checked=(code == LANG))
            a.triggered.connect(lambda _c, c=code: self.set_language(c))
            grp.addAction(a)
            lm.addAction(a)

        # quick buttons at the right end of the tab row: undo, redo, save, save as
        while self.quickbar.count():
            w = self.quickbar.takeAt(0).widget()
            if w:
                w.deleteLater()
        for a in (a_undo, a_redo, a_save, a_saveas):
            b = QToolButton(autoRaise=True)
            b.setDefaultAction(a)
            b.setIconSize(QSize(18, 18))
            b.setToolTip(f"{a.text()} ({a.shortcut().toString()})")
            self.quickbar.addWidget(b)

        nxt = QAction(self, shortcut=QKeySequence("Ctrl+Tab"))
        nxt.triggered.connect(lambda: self.tabbar.setCurrentIndex((self.tabbar.currentIndex() + 1) % self.tabbar.count()))
        prv = QAction(self, shortcut=QKeySequence("Ctrl+Shift+Tab"))
        prv.triggered.connect(lambda: self.tabbar.setCurrentIndex((self.tabbar.currentIndex() - 1) % self.tabbar.count()))
        self._extra_actions = [nxt, prv]
        self.addActions(self._extra_actions)

        self.plus.setToolTip(T("new_tab_tip"))
        self.findbar.retranslate()

    def set_language(self, code):
        global LANG
        LANG = code
        self.build_menus()
        for ed in self.editors():
            self.refresh_tab(ed)
        self.update_status()
        self.save_session()

    # ------------------------------------------------ tabs
    def editor(self) -> Editor | None:
        i = self.tabbar.currentIndex()
        return self.tabbar.tabData(i) if i >= 0 else None

    def editors(self):
        return [self.tabbar.tabData(i) for i in range(self.tabbar.count())]

    def index_of(self, ed):
        for i in range(self.tabbar.count()):
            if self.tabbar.tabData(i) is ed:
                return i
        return -1

    def new_tab(self, text="", path=None, tab_id=None, select=True) -> Editor:
        ed = Editor(self, tab_id)
        ed.setFont(self.font_)
        ed.setLineWrapMode(QPlainTextEdit.WidgetWidth if self.word_wrap else QPlainTextEdit.NoWrap)
        ed.setPlainText(text)
        ed.path = Path(path) if path else None
        ed.document().setModified(False)
        ed.textChanged.connect(self.on_edit)
        ed.cursorPositionChanged.connect(self.update_status)
        ed.document().modificationChanged.connect(lambda _m, e=ed: self.refresh_tab(e))
        self.stack.addWidget(ed)
        self.tabbar.blockSignals(True)
        idx = self.tabbar.addTab(ed.title())
        self.tabbar.setTabData(idx, ed)
        self.tabbar.blockSignals(False)
        self.refresh_tab(ed)
        if select or self.tabbar.count() == 1:
            self.tabbar.setCurrentIndex(idx)
            self.on_tab_changed(idx)
        return ed

    def refresh_tab(self, ed):
        i = self.index_of(ed)
        if i < 0:
            return
        mark = " •" if ed.dirty() else ""
        self.tabbar.setTabText(i, ed.title() + mark)
        self.tabbar.setTabToolTip(i, str(ed.path) if ed.path else T("untitled"))
        if ed is self.editor():
            self.setWindowTitle(f"{ed.title()}{mark} — Notzy")

    def on_tab_changed(self, _i):
        ed = self.editor()
        if ed:
            self.stack.setCurrentWidget(ed)
            self.refresh_tab(ed)
            self.update_status()
            ed.setFocus()
        self.autosave.start()

    def remove_tab(self, ed):
        i = self.index_of(ed)
        self.tabbar.removeTab(i)
        self.stack.removeWidget(ed)
        ed.deleteLater()

    def close_tab(self, i):
        ed = self.tabbar.tabData(i)
        if ed is None:
            return
        if ed.dirty():
            self.tabbar.setCurrentIndex(i)
            r = QMessageBox.question(
                self, "Notzy", T("ask_save", ed.title()),
                QMessageBox.Save | QMessageBox.Discard | QMessageBox.Cancel, QMessageBox.Save)
            if r == QMessageBox.Cancel or (r == QMessageBox.Save and not self.save(ed)):
                return
        self.remove_tab(ed)
        (SESSION / f"{ed.tab_id}.txt").unlink(missing_ok=True)
        if self.tabbar.count() == 0:
            self.new_tab()
        else:
            self.on_tab_changed(self.tabbar.currentIndex())
        self.save_session()

    # ------------------------------------------------ files
    def open_paths(self, paths):
        for p in paths:
            p = Path(p).expanduser().resolve()
            for i, ed in enumerate(self.editors()):
                if ed.path == p:
                    self.tabbar.setCurrentIndex(i)
                    break
            else:
                self.open_file(p)
        self.raise_()
        self.activateWindow()

    def open_file(self, p: Path):
        try:
            text, enc, eol, label = read_text_file(p) if p.exists() else ("", "utf-8", "LF", "UTF-8")
        except OSError as err:
            QMessageBox.warning(self, "Notzy", T("cant_open", p, err))
            return
        cur = self.editor()
        if cur and not cur.path and not cur.toPlainText():  # reuse an empty untitled tab
            self.remove_tab(cur)
        ed = self.new_tab(text, p)
        ed.encoding, ed.eol, ed.enc_label = enc, eol, label
        self.update_status()
        self.save_session()

    def open_dialog(self):
        ed = self.editor()
        start = str(ed.path.parent) if ed and ed.path else str(Path.home())
        paths, _ = QFileDialog.getOpenFileNames(self, T("open"), start, T("text_files"))
        if paths:
            self.open_paths(paths)

    def save(self, ed=None, as_=False) -> bool:
        ed = ed or self.editor()
        if ed.path is None or as_:
            start = str(ed.path) if ed.path else str(Path.home() / "Documents" / "untitled.txt")
            p, _ = QFileDialog.getSaveFileName(self, T("save_as"), start, T("text_files"))
            if not p:
                return False
            ed.path = Path(p)
        text = ed.toPlainText()
        if ed.eol == "CRLF":
            text = text.replace("\n", "\r\n")
        try:
            enc = ed.encoding if ed.encoding != "latin-1" else "utf-8"
            ed.path.write_bytes(text.encode(enc))
        except (OSError, UnicodeEncodeError) as err:
            QMessageBox.warning(self, "Notzy", T("cant_save", ed.path, err))
            return False
        ed.document().setModified(False)
        self.refresh_tab(ed)
        self.save_session()
        return True

    def save_all(self):
        for i, ed in enumerate(self.editors()):
            if ed.dirty():
                self.tabbar.setCurrentIndex(i)
                self.save(ed)

    # ------------------------------------------------ session
    def on_edit(self):
        self.update_status()
        self.autosave.start()

    def save_session(self):
        SESSION.mkdir(parents=True, exist_ok=True)
        tabs = []
        for ed in self.editors():
            modified = ed.document().isModified()
            if modified or ed.path is None:
                write_atomic(SESSION / f"{ed.tab_id}.txt", ed.toPlainText())
            else:
                (SESSION / f"{ed.tab_id}.txt").unlink(missing_ok=True)
            tabs.append({
                "id": ed.tab_id, "path": str(ed.path) if ed.path else None,
                "modified": modified, "cursor": ed.textCursor().position(),
                "scroll": ed.verticalScrollBar().value(),
                "encoding": ed.encoding, "enc_label": ed.enc_label, "eol": ed.eol,
            })
        state = {
            "tabs": tabs, "current": self.tabbar.currentIndex(),
            "font": self.font_.toString(), "wrap": self.word_wrap,
            "translucent": self.translucent, "opacity": self.opacity, "statusbar": self.show_status,
            "language": LANG,
            "geometry": bytes(self.saveGeometry().toBase64()).decode(),
        }
        write_atomic(SESSION_FILE, json.dumps(state, indent=1))
        keep = {t["id"] for t in tabs}
        for f in SESSION.glob("*.txt"):
            if f.stem not in keep:
                f.unlink(missing_ok=True)

    def load_session(self):
        global LANG
        try:
            state = json.loads(SESSION_FILE.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return
        LANG = state.get("language", "en") if state.get("language") in STRINGS else "en"
        if state.get("font"):
            self.font_.fromString(state["font"])
        self.word_wrap = state.get("wrap", True)
        self.translucent = state.get("translucent", True)
        self.opacity = int(min(100, max(10, state.get("opacity", 55))))
        self.show_status = state.get("statusbar", True)
        if state.get("geometry"):
            self.restoreGeometry(QByteArray.fromBase64(state["geometry"].encode()))
        for t in state.get("tabs", []):
            cache = SESSION / f"{t['id']}.txt"
            path = Path(t["path"]) if t.get("path") else None
            if cache.exists():
                text = cache.read_text(encoding="utf-8")
            elif path and path.exists():
                text = read_text_file(path)[0]
            else:
                continue
            ed = self.new_tab(text, path, t["id"], select=False)
            ed.encoding = t.get("encoding", "utf-8")
            ed.enc_label = t.get("enc_label", "UTF-8")
            ed.eol = t.get("eol", "LF")
            if t.get("modified") or (path is None and text):
                ed.document().setModified(True)
            c = ed.textCursor()
            c.setPosition(min(t.get("cursor", 0), len(text)))
            ed.setTextCursor(c)
            QTimer.singleShot(0, lambda e=ed, s=t.get("scroll", 0): e.verticalScrollBar().setValue(s))
            self.refresh_tab(ed)
        if self.tabbar.count():
            self.tabbar.setCurrentIndex(min(state.get("current", 0), self.tabbar.count() - 1))
            self.on_tab_changed(self.tabbar.currentIndex())

    def closeEvent(self, e):
        self.save_session()  # never asks; everything comes back next time
        e.accept()

    # ------------------------------------------------ editing
    def find_flags(self, backward=False):
        fl = QTextDocument.FindFlag(0)
        if backward:
            fl |= QTextDocument.FindBackward
        if self.findbar.case.isChecked():
            fl |= QTextDocument.FindCaseSensitively
        if self.findbar.whole.isChecked():
            fl |= QTextDocument.FindWholeWords
        return fl

    def find_next(self, backward=False) -> bool:
        term = self.findbar.find.text()
        ed = self.editor()
        if not term:
            self.findbar.show_bar()
            return False
        if ed.find(term, self.find_flags(backward)):
            return True
        c = ed.textCursor()  # wrap around
        c.movePosition(QTextCursor.End if backward else QTextCursor.Start)
        ed.setTextCursor(c)
        if ed.find(term, self.find_flags(backward)):
            return True
        self.statusBar().showMessage(T("not_found", term), 3000)
        return False

    def replace_one(self):
        ed = self.editor()
        term = self.findbar.find.text()
        c = ed.textCursor()
        cs = Qt.CaseSensitive if self.findbar.case.isChecked() else Qt.CaseInsensitive
        if c.hasSelection() and c.selectedText().compare(term, cs) == 0:
            c.insertText(self.findbar.repl.text())
        self.find_next()

    def replace_all(self):
        ed = self.editor()
        term, repl = self.findbar.find.text(), self.findbar.repl.text()
        if not term:
            return
        c = ed.textCursor()
        c.beginEditBlock()
        start = QTextCursor(ed.document())
        n = 0
        while True:
            found = ed.document().find(term, start, self.find_flags())
            if found.isNull():
                break
            found.insertText(repl)
            start = found
            n += 1
        c.endEditBlock()
        self.statusBar().showMessage(T("replaced", n), 3000)

    def goto_line(self):
        ed = self.editor()
        total = ed.document().blockCount()
        cur = ed.textCursor().blockNumber() + 1
        n, ok = QInputDialog.getInt(self, T("goto").rstrip("…"), T("line_no"), cur, 1, total)
        if ok:
            ed.setTextCursor(QTextCursor(ed.document().findBlockByNumber(n - 1)))
            ed.centerCursor()

    def insert_datetime(self):
        self.editor().insertPlainText(datetime.now().strftime("%H:%M %d/%m/%Y"))

    def choose_font(self):
        ok, font = QFontDialog.getFont(self.font_, self, T("font").rstrip("…"))
        if ok:
            self.font_ = font
            for ed in self.editors():
                ed.setFont(font)
                ed.zoom = 0
            self.update_status()
            self.save_session()

    def zoom(self, step, reset=False):
        ed = self.editor()
        if reset:
            ed.zoomOut(ed.zoom) if ed.zoom > 0 else ed.zoomIn(-ed.zoom)
            ed.zoom = 0
        elif -8 <= ed.zoom + step <= 40:
            ed.zoomIn(step)
            ed.zoom += step
        self.update_status()

    def toggle_wrap(self, on):
        self.word_wrap = on
        mode = QPlainTextEdit.WidgetWidth if on else QPlainTextEdit.NoWrap
        for ed in self.editors():
            ed.setLineWrapMode(mode)
        self.save_session()

    def toggle_status(self, on):
        self.show_status = on
        self.statusBar().setVisible(on)
        self.save_session()

    def choose_opacity(self):
        """Live slider; Escape restores the previous value."""
        old, was = self.opacity, self.translucent
        if not self.translucent:
            self.translucent = True
            self.apply_translucency()
        dlg = QDialog(self)
        dlg.setWindowTitle(T("opacity").rstrip("…"))
        lay = QVBoxLayout(dlg)
        lbl = QLabel(T("opacity_lbl", self.opacity))
        sl = QSlider(Qt.Horizontal, minimum=10, maximum=100, value=self.opacity)
        sl.setMinimumWidth(280)

        def changed(v):
            self.opacity = v
            lbl.setText(T("opacity_lbl", v))
            self.apply_translucency()
        sl.valueChanged.connect(changed)
        btns = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
        btns.accepted.connect(dlg.accept)
        btns.rejected.connect(dlg.reject)
        for w in (lbl, sl, btns):
            lay.addWidget(w)
        if dlg.exec() == QDialog.Accepted:
            self.save_session()
            self.build_menus()  # keep the checkbox in sync
        else:
            self.opacity, self.translucent = old, was
            self.apply_translucency()

    def toggle_translucent(self, on):
        self.translucent = on
        self.apply_translucency()
        self.save_session()

    def update_status(self):
        ed = self.editor()
        if not ed:
            return
        c = ed.textCursor()
        self.st_pos.setText(T("ln_col", c.blockNumber() + 1, c.positionInBlock() + 1))
        n = len(ed.toPlainText())
        sel = len(c.selectedText())
        self.st_chars.setText(T("sel_chars", sel, n) if sel else T("chars", n))
        base = self.font_.pointSizeF() or 11
        self.st_zoom.setText(f"{round((base + ed.zoom) / base * 100)}%")
        self.st_eol.setText("Windows (CRLF)" if ed.eol == "CRLF" else "Unix (LF)")
        self.st_enc.setText(ed.enc_label)

    # ------------------------------------------------ drag & drop
    def dragEnterEvent(self, e):
        if e.mimeData().hasUrls():
            e.acceptProposedAction()

    def dropEvent(self, e):
        self.open_paths([u.toLocalFile() for u in e.mimeData().urls() if u.isLocalFile()])


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    # single instance: hand files to the window that is already open
    sock = QLocalSocket()
    sock.connectToServer(SOCKET_NAME)
    if sock.waitForConnected(300):
        sock.write(json.dumps([str(Path(a).expanduser().resolve()) for a in args]).encode())
        sock.waitForBytesWritten(1000)
        sock.disconnectFromServer()
        return 0

    app = QApplication(sys.argv)
    app.setApplicationName("Notzy")
    app.setDesktopFileName("notzy")
    win = Window()

    server = QLocalServer()
    QLocalServer.removeServer(SOCKET_NAME)
    server.listen(SOCKET_NAME)

    def on_conn():
        c = server.nextPendingConnection()
        buf = bytearray()

        def done():
            try:
                paths = json.loads(bytes(buf).decode() or "[]")
            except ValueError:
                paths = []
            if paths:
                win.open_paths(paths)
            win.showNormal() if win.isMinimized() else None
            win.raise_()
            win.activateWindow()
            c.deleteLater()
        c.readyRead.connect(lambda: buf.extend(bytes(c.readAll())))
        c.disconnected.connect(done)
    server.newConnection.connect(on_conn)

    win.show()
    if args:
        win.open_paths(args)
    return app.exec()


if __name__ == "__main__":
    sys.exit(main())
