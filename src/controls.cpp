#include "window.h"
#include <QtWidgets>

void Window::buildFind() {
    findBar = new QWidget;
    findBar->setObjectName("findbar");
    auto l = new QVBoxLayout(findBar);
    l->setContentsMargins(8, 4, 8, 4);
    auto a = new QHBoxLayout;
    auto b = new QHBoxLayout;
    findText = new QLineEdit;
    replaceText = new QLineEdit;
    matchCase = new QCheckBox;
    whole = new QCheckBox;
    a->addWidget(findText);
    auto tool = [&](QString icon, auto cb) {
        auto btn = new QToolButton;
        btn->setAutoRaise(true);
        btn->setIcon(QIcon::fromTheme(icon));
        connect(btn, &QToolButton::clicked, this, cb);
        a->addWidget(btn);
    };
    tool("go-up", [this] { find(true); });
    tool("go-down", [this] { find(); });
    a->addWidget(matchCase);
    a->addWidget(whole);
    auto hideBar = [this] {
        findBar->hide();
        current()->setFocus();
    };
    tool("window-close", hideBar);
    auto esc = new QShortcut(QKeySequence(Qt::Key_Escape), findBar);
    esc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(esc, &QShortcut::activated, this, hideBar);
    connect(findText, &QLineEdit::returnPressed, this, [this] { find(); });
    replaceOne = new QToolButton;
    replaceAll = new QToolButton;
    connect(replaceOne, &QToolButton::clicked, this, [this] { replace(false); });
    connect(replaceAll, &QToolButton::clicked, this, [this] { replace(true); });
    b->addWidget(replaceText);
    b->addWidget(replaceOne);
    b->addWidget(replaceAll);
    b->addStretch();
    l->addLayout(a);
    l->addLayout(b);
    findBar->hide();
}

void Window::showFind(bool replace) {
    replaceText->setVisible(replace);
    replaceOne->setVisible(replace);
    replaceAll->setVisible(replace);
    if (current()->textCursor().hasSelection())
        findText->setText(current()->textCursor().selectedText());
    findBar->show();
    // Match the PySide FindBar subclass, which leaves background painting to its parent.
    findBar->setAttribute(Qt::WA_StyledBackground, false);
    findText->setFocus();
    findText->selectAll();
}

QTextDocument::FindFlags Window::flags() const {
    QTextDocument::FindFlags fl;
    if (matchCase->isChecked())
        fl |= QTextDocument::FindCaseSensitively;
    if (whole->isChecked())
        fl |= QTextDocument::FindWholeWords;
    return fl;
}

void Window::find(bool backward) {
    auto term = findText->text();
    if (term.isEmpty()) {
        showFind(false);
        return;
    }
    auto ed = current();
    auto fl = flags();
    if (backward)
        fl |= QTextDocument::FindBackward;
    if (ed->find(term, fl))
        return;
    ed->moveCursor(backward ? QTextCursor::End : QTextCursor::Start);
    if (!ed->find(term, fl))
        statusBar()->showMessage(t("not_found", term), 3000);
}

void Window::replace(bool all) {
    auto term = findText->text();
    if (term.isEmpty())
        return;
    auto ed = current();
    auto c = ed->textCursor();
    auto doc = ed->document();
    auto fl = flags();
    if (!all) {
        auto m = doc->find(term, c.selectionStart(), fl);
        if (c.hasSelection() && m.selectionStart() == c.selectionStart() &&
            m.selectionEnd() == c.selectionEnd())
            c.insertText(replaceText->text());
        find();
        return;
    }
    c.beginEditBlock();
    int count = 0;
    QTextCursor start(doc);
    while (!(start = doc->find(term, start, fl)).isNull()) {
        start.insertText(replaceText->text());
        ++count;
    }
    c.endEditBlock();
    statusBar()->showMessage(t("replaced", QString::number(count)), 3000);
}

void Window::setLanguage(const QString &code) {
    language = code;
    buildMenus();
    refresh();
    updateStatus();
    store();
}

void Window::buildMenus() {
    while (quick->count()) {
        auto item = quick->takeAt(0);
        delete item->widget();
        delete item;
    }
    for (auto action : menuBar()->actions())
        if (action->menu())
            action->menu()->deleteLater();
    menuBar()->clear();
    auto menu = menuBar()->addMenu(t("file"));
    auto add = [&](QString key, QString shortcut, auto cb, QString icon = {}) {
        auto a = menu->addAction(icon.isEmpty() ? QIcon() : QIcon::fromTheme(icon), t(key));
        a->setShortcut(QKeySequence(shortcut));
        connect(a, &QAction::triggered, this, cb);
        return a;
    };
    add("new_tab", "Ctrl+N", [this] { newTab(); }, "tab-new");
    add(
        "open", "Ctrl+O",
        [this] {
            auto dir =
                current()->path.isEmpty() ? QDir::homePath() : QFileInfo(current()->path).absolutePath();
            for (auto file : QFileDialog::getOpenFileNames(this, t("open"), dir, t("text_files")))
                requestOpen(file);
        },
        "document-open");
    menu->addSeparator();
    auto saveAction = add("save", "Ctrl+S", [this] { save(current()); }, "document-save");
    auto saveAs = add("save_as", "Ctrl+Shift+S", [this] { save(current(), true); }, "document-save-as");
    add(
        "save_all", "Ctrl+Alt+S",
        [this] {
            for (int i = 0; i < tabs->count(); ++i)
                if (at(i)->dirty()) {
                    tabs->setCurrentIndex(i);
                    if (!save(at(i)))
                        break;
                }
        },
        "document-save-all");
    menu->addSeparator();
    add("close_tab", "Ctrl+W", [this] { closeTab(tabs->currentIndex()); });
    add("exit", "Ctrl+Q", [this] { close(); }, "application-exit");
    menu = menuBar()->addMenu(t("edit"));
    auto undo = add("undo", "Ctrl+Z", [this] { current()->undo(); }, "edit-undo");
    auto redo = add("redo", "Ctrl+Y", [this] { current()->redo(); }, "edit-redo");
    redo->setShortcuts({QKeySequence("Ctrl+Y"), QKeySequence("Ctrl+Shift+Z")});
    menu->addSeparator();
    add("cut", "Ctrl+X", [this] { current()->cut(); }, "edit-cut");
    add("copy", "Ctrl+C", [this] { current()->copy(); }, "edit-copy");
    add("paste", "Ctrl+V", [this] { current()->paste(); }, "edit-paste");
    add("delete", "Del", [this] { current()->textCursor().deleteChar(); });
    menu->addSeparator();
    add("find", "Ctrl+F", [this] { showFind(false); }, "edit-find");
    add("find_next", "F3", [this] { find(); });
    add("find_prev", "Shift+F3", [this] { find(true); });
    add("replace", "Ctrl+H", [this] { showFind(true); }, "edit-find-replace");
    add("goto", "Ctrl+G", [this] {
        bool ok;
        auto ed = current();
        int line = QInputDialog::getInt(this, t("goto").remove("…"), t("line_no"),
                                        ed->textCursor().blockNumber() + 1, 1, ed->blockCount(), 1, &ok);
        if (ok) {
            ed->setTextCursor(QTextCursor(ed->document()->findBlockByNumber(line - 1)));
            ed->centerCursor();
        }
    });
    menu->addSeparator();
    add("select_all", "Ctrl+A", [this] { current()->selectAll(); });
    add("datetime", "F5", [this] {
        current()->insertPlainText(QDateTime::currentDateTime().toString("HH:mm dd/MM/yyyy"));
    });
    menu->addSeparator();
    add(
        "font", "",
        [this] {
            bool ok;
            auto f = QFontDialog::getFont(&ok, editorFont, this, t("font").remove("…"));
            if (!ok)
                return;
            editorFont = f;
            for (int i = 0; i < tabs->count(); ++i) {
                at(i)->setFont(f);
                at(i)->zoom = 0;
                if (!at(i)->deferred.isEmpty())
                    at(i)->deferred["zoom"] = 0;
            }
            updateStatus();
            store();
        },
        "preferences-desktop-font");
    menu = menuBar()->addMenu(t("view"));
    auto plusZoom = add("zoom_in", "Ctrl++", [this] { changeZoom(1); }, "zoom-in");
    plusZoom->setShortcuts({QKeySequence("Ctrl++"), QKeySequence("Ctrl+=")});
    add("zoom_out", "Ctrl+-", [this] { changeZoom(-1); }, "zoom-out");
    add("zoom_reset", "Ctrl+0", [this] { changeZoom(0); }, "zoom-original");
    menu->addSeparator();
    auto toggle = [&](QString key, QString shortcut, bool on, auto cb) {
        auto a = add(key, shortcut, cb);
        a->setCheckable(true);
        a->setChecked(on);
    };
    toggle("statusbar", "", showStatus, [this](bool on) {
        showStatus = on;
        statusBar()->setVisible(on);
        store();
    });
    toggle("wrap", "Alt+Z", wrap, [this](bool on) {
        wrap = on;
        for (int i = 0; i < tabs->count(); ++i)
            at(i)->setLineWrapMode(on ? Editor::WidgetWidth : Editor::NoWrap);
        store();
    });
    toggle("translucent", "", translucent, [this](bool on) {
        translucent = on;
        styleWindow();
        store();
    });
    add("opacity", "", [this] { setOpacity(); }, "preferences-desktop-effects");
    menu->addSeparator();
    auto langs = menu->addMenu(QIcon::fromTheme("preferences-desktop-locale"), t("language"));
    auto group = new QActionGroup(langs);
    for (QString code : {"en", "id"}) {
        auto a = langs->addAction(code == "en" ? "English" : "Bahasa Indonesia");
        a->setCheckable(true);
        a->setChecked(code == language);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, code] { setLanguage(code); });
    }
    for (auto action : {undo, redo, saveAction, saveAs}) {
        auto b = new QToolButton;
        b->setAutoRaise(true);
        b->setDefaultAction(action);
        b->setIconSize(QSize(18, 18));
        b->setToolTip(action->text() + " (" + action->shortcut().toString() + ")");
        quick->addWidget(b);
    }
    plus->setToolTip(t("new_tab_tip"));
    findText->setPlaceholderText(t("find_ph"));
    replaceText->setPlaceholderText(t("replace_ph"));
    matchCase->setText(t("match_case"));
    whole->setText(t("whole_word"));
    replaceOne->setText(t("replace_one"));
    replaceAll->setText(t("replace_all"));
}

void Window::setOpacity() {
    int old = opacity;
    bool was = translucent;
    translucent = true;
    styleWindow();
    QDialog dialog(this);
    dialog.setWindowTitle(t("opacity").remove("…"));
    auto l = new QVBoxLayout(&dialog);
    auto label = new QLabel(t("opacity_lbl", QString::number(opacity)));
    auto sl = new QSlider(Qt::Horizontal);
    sl->setRange(10, 100);
    sl->setValue(opacity);
    sl->setMinimumWidth(280);
    connect(sl, &QSlider::valueChanged, this, [this, label](int value) {
        opacity = value;
        label->setText(t("opacity_lbl", QString::number(value)));
        styleWindow();
    });
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    l->addWidget(label);
    l->addWidget(sl);
    l->addWidget(buttons);
    if (dialog.exec() == QDialog::Accepted) {
        buildMenus();
    } else {
        opacity = old;
        translucent = was;
        styleWindow();
    }
    store();
}
