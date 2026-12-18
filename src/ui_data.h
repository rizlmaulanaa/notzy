#pragma once

constexpr char labels[] = R"notzy({
  "en": {
    "untitled": "Untitled",
    "file": "&File",
    "edit": "&Edit",
    "view": "&View",
    "new_tab": "New tab",
    "open": "Open…",
    "save": "Save",
    "save_as": "Save as…",
    "save_all": "Save all",
    "close_tab": "Close tab",
    "exit": "Exit",
    "undo": "Undo",
    "redo": "Redo",
    "cut": "Cut",
    "copy": "Copy",
    "paste": "Paste",
    "delete": "Delete",
    "find": "Find…",
    "find_next": "Find next",
    "find_prev": "Find previous",
    "replace": "Replace…",
    "goto": "Go to line…",
    "select_all": "Select all",
    "datetime": "Time/Date",
    "font": "Font…",
    "zoom_in": "Zoom in",
    "zoom_out": "Zoom out",
    "zoom_reset": "Restore default zoom",
    "statusbar": "Status bar",
    "wrap": "Word wrap",
    "translucent": "Translucent background",
    "opacity": "Background opacity…",
    "opacity_lbl": "Opacity: {0}%",
    "language": "Language",
    "find_ph": "Find",
    "replace_ph": "Replace with",
    "match_case": "Match case",
    "whole_word": "Whole word",
    "replace_one": "Replace",
    "replace_all": "Replace all",
    "not_found": "Cannot find \"{0}\"",
    "replaced": "{0} replaced",
    "line_no": "Line number:",
    "ln_col": "Ln {0}, Col {1}",
    "chars": "{0} characters",
    "sel_chars": "{0} of {1} characters",
    "ask_save": "Do you want to save changes to {0}?",
    "cant_open": "Cannot open {0}:\n{1}",
    "cant_save": "Cannot save {0}:\n{1}",
    "conflict": "{0} changed or was removed outside Notzy. Overwrite it?",
    "changed": "The file changed while saving. Try again.",
    "in_use": "This file is already open in another tab.",
    "recovery": "Session recovery. Check your tabs and remaining drafts in {0}.",
    "session_error": "Could not save the session. {0}",
    "close_error": "Your latest edits may be lost. Retry or cancel to keep Notzy open.",
    "text_files": "Text files (*.txt);;All files (*)",
    "new_tab_tip": "New tab (Ctrl+N)"
  },
  "id": {
    "untitled": "Tanpa judul",
    "file": "&File",
    "edit": "&Edit",
    "view": "&Tampilan",
    "new_tab": "Tab baru",
    "open": "Buka…",
    "save": "Simpan",
    "save_as": "Simpan sebagai…",
    "save_all": "Simpan semua",
    "close_tab": "Tutup tab",
    "exit": "Keluar",
    "undo": "Urungkan",
    "redo": "Ulangi",
    "cut": "Potong",
    "copy": "Salin",
    "paste": "Tempel",
    "delete": "Hapus",
    "find": "Cari…",
    "find_next": "Cari berikutnya",
    "find_prev": "Cari sebelumnya",
    "replace": "Ganti…",
    "goto": "Pergi ke baris…",
    "select_all": "Pilih semua",
    "datetime": "Waktu/Tanggal",
    "font": "Font…",
    "zoom_in": "Perbesar",
    "zoom_out": "Perkecil",
    "zoom_reset": "Kembalikan zoom",
    "statusbar": "Status bar",
    "wrap": "Bungkus kata",
    "translucent": "Latar transparan",
    "opacity": "Opasitas latar…",
    "opacity_lbl": "Opasitas: {0}%",
    "language": "Bahasa",
    "find_ph": "Cari",
    "replace_ph": "Ganti dengan",
    "match_case": "Huruf besar/kecil",
    "whole_word": "Seluruh kata",
    "replace_one": "Ganti",
    "replace_all": "Ganti semua",
    "not_found": "\"{0}\" tidak ditemukan",
    "replaced": "{0} diganti",
    "line_no": "Nomor baris:",
    "ln_col": "Brs {0}, Kol {1}",
    "chars": "{0} karakter",
    "sel_chars": "{0} dari {1} karakter",
    "ask_save": "Simpan perubahan pada {0}?",
    "cant_open": "Tidak bisa membuka {0}:\n{1}",
    "cant_save": "Gagal menyimpan {0}:\n{1}",
    "conflict": "{0} berubah atau dihapus di luar Notzy. Timpa file ini?",
    "changed": "File berubah saat disimpan. Coba lagi.",
    "in_use": "File ini sudah terbuka di tab lain.",
    "recovery": "Pemulihan sesi. Periksa tab dan sisa draf di {0}.",
    "session_error": "Gagal menyimpan sesi. {0}",
    "close_error": "Perubahan terakhir bisa hilang. Coba lagi atau batalkan untuk tetap membuka Notzy.",
    "text_files": "Teks (*.txt);;Semua file (*)",
    "new_tab_tip": "Tab baru (Ctrl+N)"
  }
})notzy";
constexpr char separators[] = R"notzy(
QMenuBar { border-bottom: 1px solid rgba(255, 255, 255, 22); }
QWidget#tabrow { border-bottom: 1px solid rgba(0, 0, 0, 90); background: rgba(0, 0, 0, 28); }
QWidget#shadow { background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                 stop:0 rgba(0, 0, 0, 70), stop:1 rgba(0, 0, 0, 0)); }
QStatusBar { border-top: 1px solid rgba(255, 255, 255, 22); }
QWidget#findbar { border-top: 1px solid rgba(255, 255, 255, 22); }
QPlainTextEdit { padding-left: 6px; }
)notzy";
constexpr char glass[] = R"notzy(
QMainWindow { background: transparent; }
QWidget#central { background: rgba(24, 26, 30, %1); }
QPlainTextEdit { background: transparent; }
QPlainTextEdit > QWidget { background: transparent; }
QTabBar, QWidget#findbar { background: transparent; }
QTabBar::tab { background: transparent; padding: 6px 14px; border: none;
               border-radius: 6px; margin: 4px 2px; }
QTabBar::tab:selected { background: rgba(255, 255, 255, 28); }
QTabBar::tab:hover:!selected { background: rgba(255, 255, 255, 14); }
QStatusBar { background: rgba(24, 26, 30, %1); }
QMenuBar { background: rgba(24, 26, 30, %1); }
)notzy";
