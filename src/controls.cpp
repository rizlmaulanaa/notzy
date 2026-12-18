#include "window.h"
#include <QtWidgets>

namespace {
// Draw in a 20-unit square so the same outlines work in menus and on HiDPI toolbars.
class ActionIcon final : public QIconEngine {
  public:
    enum Shape { Undo, Redo, Save, SaveAs };
    explicit ActionIcon(Shape shape) : shape(shape) {}
    QIconEngine *clone() const override { return new ActionIcon(shape); }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap image(size);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        paint(&painter, image.rect(), mode, state);
        return image;
    }

    void paint(QPainter *p, const QRect &rect, QIcon::Mode mode, QIcon::State) override {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(rect.x(), rect.y());
        p->scale(rect.width() / 20.0, rect.height() / 20.0);
        const auto group = mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active;
        const auto role = mode == QIcon::Selected ? QPalette::HighlightedText : QPalette::ButtonText;
        p->setPen(QPen(QApplication::palette().color(group, role), 1.8, Qt::SolidLine, Qt::RoundCap,
                       Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        QPainterPath path;
        if (shape == Undo || shape == Redo) {
            if (shape == Redo) {
                p->translate(20, 0);
                p->scale(-1, 1);
            }
            path.moveTo(7, 3);
            path.lineTo(3, 7);
            path.lineTo(7, 11);
            path.moveTo(3, 7);
            path.lineTo(12.5, 7);
            path.cubicTo(18.5, 7, 18.5, 16, 12.5, 16);
            path.lineTo(7, 16);
        } else {
            path.moveTo(17, 8);
            path.lineTo(17, 6);
            path.lineTo(14, 3);
            path.lineTo(5, 3);
            path.quadTo(3, 3, 3, 5);
            path.lineTo(3, 15);
            path.quadTo(3, 17, 5, 17);
            path.lineTo(8, 17);
            if (shape == Save) {
                path.lineTo(15, 17);
                path.quadTo(17, 17, 17, 15);
                path.closeSubpath();
                path.moveTo(7, 17);
                path.lineTo(7, 12);
                path.lineTo(13, 12);
                path.lineTo(13, 17);
            } else {
                // Leave the bottom corner open for the pencil.
                path.moveTo(11, 17.5);
                path.lineTo(11.6, 14.8);
                path.lineTo(16.2, 10.2);
                path.quadTo(18.9, 9.6, 18.3, 12.3);
                path.lineTo(13.7, 16.9);
                path.closeSubpath();
            }
            path.moveTo(7, 3);
            path.lineTo(7, 7);
            path.lineTo(12, 7);
            path.lineTo(12, 3);
        }
        p->drawPath(path);
        p->restore();
    }

  private:
    Shape shape;
};
} // namespace

void Window::setLanguage(const QString &code) {
    prefs.language = code;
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
        a->setObjectName(key);
        a->setShortcut(QKeySequence(shortcut));
        connect(a, &QAction::triggered, this, cb);
        return a;
    };
    auto newAction = add("new_tab", "Ctrl+N", [this] { newTab(); }, "tab-new");
    newAction->setShortcuts({QKeySequence("Ctrl+N"), QKeySequence("Ctrl+T")});
    add(
        "open", "Ctrl+O",
        [this] {
            auto dir =
                current()->path.isEmpty() ? QDir::homePath() : QFileInfo(current()->path).absolutePath();
            for (auto file : QFileDialog::getOpenFileNames(this, t("open"), dir, t("text_files")))
                requestOpen(file);
        },
        "document-open");
    recentMenu = menu->addMenu(t("recent"));
    recentMenu->setObjectName("recent");
    connect(recentMenu, &QMenu::aboutToShow, this, &Window::fillRecent);
    restoreAction = add("restore_drafts", "", [this] { restoreDrafts(); });
    restoreAction->setVisible(!parked.isEmpty());
    menu->addSeparator();
    auto saveAction = add("save", "Ctrl+S", [this] { save(current()); });
    auto saveAs = add("save_as", "Ctrl+Shift+S", [this] { save(current(), true); });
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
    add("duplicate", "Ctrl+Shift+D", [this] { duplicate(current()); });
    reopenAction = add("reopen", "Ctrl+Shift+T", [this] { reopen(); });
    reopenAction->setEnabled(!closed.isEmpty());
    add("close_tab", "Ctrl+W", [this] { closeTab(tabs->currentIndex()); });
    add("exit", "Ctrl+Q", [this] { close(); }, "application-exit");
    menu = menuBar()->addMenu(t("edit"));
    auto undo = add("undo", "Ctrl+Z", [this] { current()->undo(); });
    auto redo = add("redo", "Ctrl+Y", [this] { current()->redo(); });
    redo->setShortcuts({QKeySequence("Ctrl+Y"), QKeySequence("Ctrl+Shift+Z")});
    menu->addSeparator();
    add("cut", "Ctrl+X", [this] { current()->cut(); }, "edit-cut");
    add("copy", "Ctrl+C", [this] { current()->copy(); }, "edit-copy");
    add("paste", "Ctrl+V", [this] { current()->paste(); }, "edit-paste");
    add("delete", "Del", [this] { current()->textCursor().deleteChar(); });
    menu->addSeparator();
    add("find", "Ctrl+F", [this] { showFind(false); }, "edit-find");
    add("find_tabs", "Ctrl+Shift+F", [this] { searchTabs(); });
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
    auto format = [&](QString key, QString shortcut, QString marker, QString icon) {
        auto action = add(
            key, shortcut,
            [this, marker] {
                if (auto ed = current(); ed && !findBar->isAncestorOf(QApplication::focusWidget()))
                    ed->toggleFormat(marker);
            },
            icon);
        action->setEnabled(prefs.formatting);
    };
    format("bold", "Ctrl+B", "*", "format-text-bold");
    format("italic", "Ctrl+I", "_", "format-text-italic");
    format("underline", "Ctrl+U", "++", "format-text-underline");
    format("inline_code", "Ctrl+E", "'", "format-text-code");
    menu->addSeparator();
    add(
        "font", "",
        [this] {
            bool ok;
            auto f = QFontDialog::getFont(&ok, prefs.editorFont, this, t("font").remove("…"));
            if (!ok)
                return;
            prefs.editorFont = f;
            for (int i = 0; i < tabs->count(); ++i) {
                at(i)->setFont(f);
                at(i)->zoom = 0;
                updateTabWidth(at(i));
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
    toggle("statusbar", "", prefs.showStatus, [this](bool on) {
        prefs.showStatus = on;
        statusBar()->setVisible(on);
        store();
    });
    toggle("wrap", "Alt+Z", prefs.wrap, [this](bool on) {
        prefs.wrap = on;
        for (int i = 0; i < tabs->count(); ++i)
            at(i)->setLineWrapMode(on ? Editor::WidgetWidth : Editor::NoWrap);
        store();
    });
    toggle("auto_titles", "", prefs.autoTitles, [this](bool on) {
        prefs.autoTitles = on;
        for (int i = 0; i < tabs->count(); ++i) {
            auto ed = at(i);
            ed->headingChanged = true;
            if (!on) {
                ed->heading.clear();
                ed->deferred.remove("title");
            }
        }
        refresh();
        store();
    });
    toggle("top", "", prefs.onTop, [this](bool on) {
        prefs.onTop = on;
        applyTop();
        store();
    });
    toggle("translucent", "", prefs.translucent, [this](bool on) {
        prefs.translucent = on;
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
        a->setChecked(code == prefs.language);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, code] { setLanguage(code); });
    }
    menu->addSeparator();
    add("settings", "Ctrl+,", [this] { showSettings(); }, "preferences-system");

    auto addButton = [this](QAction *action, ActionIcon::Shape shape) {
        action->setIcon(QIcon(new ActionIcon(shape)));
        auto b = new QToolButton;
        b->setAutoRaise(true);
        b->setDefaultAction(action);
        b->setAccessibleName(action->text());
        b->setIconSize(QSize(20, 20));
        b->setMinimumSize(32, 32);
        b->setToolTip(action->text() + " (" + action->shortcut().toString() + ")");
        quick->addWidget(b);
    };
    addButton(undo, ActionIcon::Undo);
    addButton(redo, ActionIcon::Redo);
    quick->addSpacing(8);
    addButton(saveAction, ActionIcon::Save);
    addButton(saveAs, ActionIcon::SaveAs);
    plus->setToolTip(t("new_tab_tip"));
    findText->setPlaceholderText(t("find_ph"));
    replaceText->setPlaceholderText(t("replace_ph"));
    matchCase->setText(t("match_case"));
    whole->setText(t("whole_word"));
    wrapSearch->setText(t("wrap_search"));
    selectionOnly->setText(t("selection_only"));
    replaceOne->setText(t("replace_one"));
    replaceAll->setText(t("replace_all"));
}

void Window::setOpacity() {
    int old = prefs.opacity;
    bool was = prefs.translucent;
    prefs.translucent = true;
    styleWindow();
    QDialog dialog(this);
    dialog.setWindowTitle(t("opacity").remove("…"));
    auto l = new QVBoxLayout(&dialog);
    auto label = new QLabel(t("opacity_lbl", QString::number(prefs.opacity)));
    auto sl = new QSlider(Qt::Horizontal);
    sl->setRange(10, 100);
    sl->setValue(prefs.opacity);
    sl->setMinimumWidth(280);
    connect(sl, &QSlider::valueChanged, this, [this, label](int value) {
        prefs.opacity = value;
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
        prefs.opacity = old;
        prefs.translucent = was;
        styleWindow();
    }
    store();
}
