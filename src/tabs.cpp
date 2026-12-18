#include "window.h"
#include <QtWidgets>

// Read just enough of the first nonblank block to produce the title. A log
// file or a huge paste can consist of one line containing millions of bytes.
QString Editor::firstLine() {
    if (!headingChanged || !deferred.isEmpty())
        return heading;
    headingChanged = false;
    heading.clear();
    for (auto block = document()->begin(); block.isValid(); block = block.next()) {
        if (block.length() <= 1)
            continue;
        QTextCursor c(block);
        const int end = block.position() + block.length() - 1;
        while (c.position() < end) {
            const int start = c.position();
            c.setPosition(qMin(start + 512, end), QTextCursor::KeepAnchor);
            const QString chunk = c.selectedText();
            c.clearSelection();
            if (chunk.trimmed().isEmpty())
                continue;
            heading = chunk.trimmed();
            if (c.position() < end) {
                if (heading.back().isHighSurrogate())
                    heading.chop(1);
                heading += "…";
            }
            return heading;
        }
    }
    return {};
}

static QString shortened(const QString &name, int length) {
    if (name.size() <= length)
        return name;
    QTextBoundaryFinder boundary(QTextBoundaryFinder::Grapheme, name);
    int cut = 0;
    for (int i = 0; i < length; i++) {
        int next = boundary.toNextBoundary();
        if (next < 0 || next == name.size())
            return name;
        if (i + 1 < length)
            cut = next;
    }
    return name.left(cut).trimmed() + "…";
}

QString Window::title(Editor *ed) const {
    if (!ed->path.isEmpty())
        return QFileInfo(ed->path).fileName();
    if (prefs.autoTitles && !ed->firstLine().isEmpty())
        return shortened(ed->heading.simplified().section(' ', 0, prefs.titleWords - 1),
                         prefs.titleLength);
    return t("untitled");
}

QString Window::suggestedName(Editor *ed) const {
    QString stem = prefs.autoTitles ? ed->firstLine().simplified() : QString();
    static const QRegularExpression invalid(R"bad([\\/:*?"<>|\p{Cc}\p{Cf}])bad");
    stem.replace(invalid, "_");
    stem.remove(QRegularExpression("^\\.+|[. ]+$"));
    if (stem.endsWith(".txt", Qt::CaseInsensitive))
        stem.chop(4);
    if (stem.isEmpty())
        stem = "untitled";
    // Leave space for the extension on filesystems with a 255 byte limit.
    while (stem.toUtf8().size() > 240) {
        QTextBoundaryFinder cut(QTextBoundaryFinder::Grapheme, stem);
        cut.toEnd();
        stem.truncate(qMax(0, cut.toPreviousBoundary()));
    }
    return (stem.isEmpty() ? QString("untitled") : stem) + ".txt";
}

void Window::remember(const QString &path) {
    if (!prefs.rememberRecent || path.isEmpty() || !QFileInfo(path).isFile())
        return;
    recent.removeAll(path);
    recent.prepend(path);
    while (recent.size() > 20)
        recent.removeLast();
    idle.start();
}

void Window::fillRecent() {
    recentMenu->clear();
    if (recent.isEmpty())
        recentMenu->addAction(t("no_recent"))->setEnabled(false);
    for (const auto &path : std::as_const(recent)) {
        auto action = recentMenu->addAction(QString(path).replace("&", "&&"));
        action->setData(path);
        connect(action, &QAction::triggered, this, [this, path] {
            if (!QFileInfo(path).isFile()) {
                statusBar()->showMessage(t("missing", path), 4000);
                return;
            }
            requestOpen(path);
        });
    }
    recentMenu->addSeparator();
    auto clear = recentMenu->addAction(t("clear_recent"));
    clear->setEnabled(!recent.isEmpty());
    connect(clear, &QAction::triggered, this, [this] {
        recent.clear();
        store();
    });
    auto keep = recentMenu->addAction(t("remember"));
    keep->setCheckable(true);
    keep->setChecked(prefs.rememberRecent);
    connect(keep, &QAction::triggered, this, [this](bool on) {
        prefs.rememberRecent = on;
        if (!on)
            recent.clear();
        store();
    });
}

int Window::indexOf(Editor *ed) const {
    for (int i = 0; i < tabs->count(); ++i)
        if (at(i) == ed)
            return i;
    return -1;
}

void Window::arrangePins() {
    QSignalBlocker guard(tabs);
    int front = 0;
    for (int i = 0; i < tabs->count(); ++i) {
        if (at(i)->pinned)
            tabs->moveTab(i, front++);
    }
}

void Window::setPin(Editor *ed, bool pin) {
    ed->pinned = pin;
    arrangePins();
    refresh();
    idle.start();
}

void Window::duplicate(Editor *ed) {
    if (!materialize(ed))
        return;
    auto copy = newTab(ed->toPlainText());
    copy->document()->setModified(!copy->document()->isEmpty());
    copy->zoom = ed->zoom;
    copy->zoomIn(copy->zoom);
    updateTabWidth(copy);
    auto cursor = copy->textCursor();
    cursor.setPosition(ed->textCursor().position());
    copy->setTextCursor(cursor);
    copy->verticalScrollBar()->setValue(ed->verticalScrollBar()->value());
    refresh();
    updateStatus();
}

static constexpr int maxHistoryUnits = 4 * 1024 * 1024; // 8 MiB of UTF-16 text

void Window::rememberClosed(Editor *ed, int index) {
    if (ed->isReadOnly())
        return;
    auto meta = ed->deferred;
    bool modified = ed->dirty() || (ed->path.isEmpty() && !ed->document()->isEmpty());
    if (!modified && ed->path.isEmpty())
        return;
    if (modified && ed->document()->characterCount() - 1 > maxHistoryUnits)
        return;
    ClosedTab saved{ed->path,
                    modified ? ed->toPlainText() : QString(),
                    ed->encoding,
                    ed->diskStamp,
                    index,
                    meta["cursor"].toInt(ed->textCursor().position()),
                    meta["scroll"].toInt(ed->verticalScrollBar()->value()),
                    meta["zoom"].toInt(ed->zoom),
                    ed->crlf,
                    modified,
                    ed->pinned};
    closed.append(saved);
    qsizetype units = 0;
    for (const auto &item : std::as_const(closed))
        units += item.text.size();
    while (closed.size() > 10 || units > maxHistoryUnits)
        units -= closed.takeFirst().text.size();
    reopenAction->setEnabled(!closed.isEmpty());
}

void Window::reopen() {
    if (closed.isEmpty())
        return;
    auto saved = closed.takeLast();
    reopenAction->setEnabled(!closed.isEmpty());
    if (!saved.modified) {
        if (selectPath(saved.path))
            return;
        if (!QFileInfo(saved.path).isFile() || !open(saved.path)) {
            statusBar()->showMessage(t("missing", saved.path), 4000);
            return;
        }
    } else {
        // Never replace another open buffer with the same path.
        for (int i = 0; i < tabs->count(); i++)
            if (at(i)->path == saved.path)
                saved.path.clear();
        auto c = current();
        if (!c->pinned && c->path.isEmpty() && c->deferred.isEmpty() && c->document()->isEmpty())
            remove(tabs->currentIndex());
        auto ed = newTab(saved.text, saved.path);
        ed->encoding = saved.encoding;
        ed->crlf = saved.crlf;
        ed->diskStamp = saved.stamp;
        ed->document()->setModified(true);
    }
    auto ed = current();
    tabs->moveTab(tabs->currentIndex(), qMin(saved.index, tabs->count() - 1));
    setPin(ed, saved.pinned);
    ed->zoom = saved.zoom;
    ed->zoomIn(saved.zoom);
    updateTabWidth(ed);
    auto cursor = ed->textCursor();
    cursor.setPosition(qBound(0, saved.cursor, ed->document()->characterCount() - 1));
    ed->setTextCursor(cursor);
    ed->verticalScrollBar()->setValue(saved.scroll);
    updateStatus();
    store();
}

void Window::closeTab(int i) {
    if (auto ed = at(i))
        closeGroup({ed});
}

void Window::closeGroup(const QList<Editor *> &group) {
    auto original = current();
    // Obtain all decisions before removing anything. A cancelled Save As or
    // a failed save leaves the entire group accessible.
    for (auto ed : group) {
        if (indexOf(ed) < 0)
            continue;
        if (!ed->deferred.isEmpty() && (ed->dirty() || QFile::exists(dir + "/" + ed->key + ".txt")))
            materialize(ed);
        if (ed->isReadOnly() || !ed->dirty())
            continue;
        tabs->setCurrentIndex(indexOf(ed));
        QMessageBox question(QMessageBox::Question, "Notzy", t("ask_save", title(ed)),
                             QMessageBox::Save | QMessageBox::Cancel | QMessageBox::Discard, this);
        question.setTextFormat(Qt::PlainText);
        question.setDefaultButton(QMessageBox::Save);
        if (ed->document()->characterCount() - 1 <= maxHistoryUnits)
            question.setInformativeText(t("closed_hint"));
        int choice = question.exec();
        if (choice != QMessageBox::Discard && (choice != QMessageBox::Save || !save(ed))) {
            tabs->setCurrentIndex(indexOf(original));
            return;
        }
    }
    QSignalBlocker guard(tabs);
    for (auto ed : group)
        if (indexOf(ed) >= 0)
            rememberClosed(ed, indexOf(ed));
    for (auto ed : group)
        if (indexOf(ed) >= 0)
            remove(indexOf(ed));
    if (indexOf(original) >= 0)
        tabs->setCurrentIndex(indexOf(original));
    guard.unblock();
    if (!tabs->count())
        newTab();
    else
        activate();
    store();
}

void Window::tabMenu(const QPoint &point) {
    const auto index = tabs->tabAt(point);
    if (index < 0)
        return;
    auto ed = at(index);
    QMenu menu(this);
    auto item = [&](QString key, QString shortcut, auto callback, bool enabled = true) {
        auto action = menu.addAction(t(key) + (shortcut.isEmpty() ? QString() : "\t" + shortcut));
        action->setEnabled(enabled);
        connect(action, &QAction::triggered, this, [this, ed, callback] {
            if (indexOf(ed) >= 0)
                callback();
        });
    };
    item("new_tab", "Ctrl+T", [this] { newTab(); });
    item("duplicate", "Ctrl+Shift+D", [this, ed] { duplicate(ed); });
    item(ed->pinned ? "unpin" : "pin", "", [this, ed] { setPin(ed, !ed->pinned); });
    menu.addSeparator();
    item("save", "Ctrl+S", [this, ed] { save(ed); });
    item("save_as", "Ctrl+Shift+S", [this, ed] { save(ed, true); });
    menu.addSeparator();
    item("copy_path", "", [ed] { QApplication::clipboard()->setText(ed->path); }, !ed->path.isEmpty());
    item(
        "folder", "",
        [ed] { QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(ed->path).absolutePath())); },
        !ed->path.isEmpty());
    menu.addSeparator();
    item("close_tab", "Ctrl+W", [this, ed] { closeTab(indexOf(ed)); });
    QList<Editor *> all, others, right;
    for (int i = 0; i < tabs->count(); ++i) {
        if (at(i)->pinned)
            continue;
        all << at(i);
        if (i != index)
            others << at(i);
        if (i > index)
            right << at(i);
    }
    item("close_others", "", [this, others] { closeGroup(others); }, !others.isEmpty());
    item("close_right", "", [this, right] { closeGroup(right); }, !right.isEmpty());
    item("close_all", "", [this, all] { closeGroup(all); }, !all.isEmpty());
    menu.addSeparator();
    item("reopen", "Ctrl+Shift+T", [this] { reopen(); }, !closed.isEmpty());
    menu.exec(tabs->mapToGlobal(point));
}

void Window::applyTop() {
    bool visible = isVisible();
    setWindowFlag(Qt::WindowStaysOnTopHint, prefs.onTop);
    if (visible)
        show();
}
