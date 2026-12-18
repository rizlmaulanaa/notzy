#include "window.h"
#include <QtConcurrentRun>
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
    matchCount = new QLabel;
    matchCount->setObjectName("matchCount");
    a->addWidget(matchCount);
    wrapSearch = new QCheckBox;
    wrapSearch->setChecked(true);
    selectionOnly = new QCheckBox;
    selectionOnly->setObjectName("selectionOnly");
    findDelay.setSingleShot(true);
    findDelay.setInterval(180);
    connect(&findDelay, &QTimer::timeout, this, &Window::updateMatches);
    connect(findText, &QLineEdit::textChanged, this, [this] { findDelay.start(); });
    for (auto box : {matchCase, whole})
        connect(box, &QCheckBox::toggled, this, [this] { findDelay.start(); });
    connect(selectionOnly, &QCheckBox::toggled, this, [this](bool checked) {
        if (checked && !current()->textCursor().hasSelection()) {
            selectionOnly->setChecked(false);
            return;
        }
        scope = checked ? current()->textCursor() : QTextCursor();
        findDelay.start();
    });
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
        findDelay.stop();
        current()->setExtraSelections({});
        resetScope();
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
    b->addWidget(selectionOnly);
    b->addWidget(wrapSearch);
    l->addLayout(a);
    l->addLayout(b);
    findBar->hide();
}

void Window::showFind(bool replace) {
    replaceText->setVisible(replace);
    replaceOne->setVisible(replace);
    replaceAll->setVisible(replace);
    resetScope();
    const auto cursor = current()->textCursor();
    if (cursor.hasSelection() && cursor.selectionEnd() - cursor.selectionStart() <= 256 &&
        !cursor.selectedText().contains(QChar::ParagraphSeparator))
        findText->setText(cursor.selectedText());
    findBar->show();
    findDelay.start();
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

void Window::resetScope() {
    selectionOnly->setChecked(false);
    scope = QTextCursor();
    matchCount->clear();
}

void Window::updateMatches() {
    auto ed = current();
    if (!ed || !findBar->isVisible())
        return;
    auto term = findText->text();
    auto doc = ed->document();
    auto options = flags();
    auto selected = ed->textCursor();
    const int end = scope.isNull() ? doc->characterCount() - 1 : scope.selectionEnd();
    int pos = scope.isNull() ? 0 : scope.selectionStart();
    int count = 0, number = 0;
    QList<QTextEdit::ExtraSelection> ranges;
    QTextCharFormat fmt;
    auto highlight = palette().color(QPalette::Highlight);
    highlight.setAlpha(100);
    fmt.setBackground(highlight);
    // Limit cursor allocations and scanning for common strings in large logs.
    const int limit = 10000;
    QElapsedTimer timer;
    timer.start();
    bool partial = false;
    while (!term.isEmpty() && count < limit && pos < end) {
        auto match = doc->find(term, pos, options);
        if (match.isNull() || match.selectionEnd() > end)
            break;
        ++count;
        if (match.selectionStart() == selected.selectionStart() &&
            match.selectionEnd() == selected.selectionEnd())
            number = count;
        if (count <= 1000)
            ranges.append({match, fmt});
        pos = match.selectionEnd();
        if (count % 64 == 0 && timer.elapsed() > 25) {
            partial = true;
            break;
        }
    }
    auto total = QString::number(count) + (partial || count == limit ? "+" : "");
    matchCount->setText(term.isEmpty() ? QString()
                                       : (number ? QString::number(number) + " / " : "") + total);
    ed->setExtraSelections(ranges);
}

void Window::find(bool backward) {
    auto term = findText->text();
    if (term.isEmpty()) {
        showFind(false);
        return;
    }
    auto ed = current();
    auto doc = ed->document();
    auto fl = flags();
    if (backward)
        fl |= QTextDocument::FindBackward;
    const int lo = scope.isNull() ? 0 : scope.selectionStart();
    const int hi = scope.isNull() ? doc->characterCount() - 1 : scope.selectionEnd();
    const auto c = ed->textCursor();
    auto search = [&](int from) {
        auto m = doc->find(term, from, fl);
        if (m.isNull() || m.selectionStart() < lo || m.selectionEnd() > hi)
            return false;
        ed->setTextCursor(m);
        ed->ensureCursorVisible();
        return true;
    };
    int from = backward ? c.selectionStart() : c.selectionEnd();
    if (!scope.isNull() && c.selectionStart() == lo && c.selectionEnd() == hi)
        from = backward ? hi : lo;
    if (!search(qBound(lo, from, hi)) && !(wrapSearch->isChecked() && search(backward ? hi : lo)))
        statusBar()->showMessage(t("not_found", term), 3000);
    if (findBar->isVisible())
        findDelay.start();
}

void Window::replace(bool all) {
    auto term = findText->text();
    auto ed = current();
    if (term.isEmpty() || ed->isReadOnly())
        return;
    auto doc = ed->document();
    const bool limited = !scope.isNull();
    const int lo = limited ? scope.selectionStart() : 0;
    int hi = limited ? scope.selectionEnd() : doc->characterCount() - 1;
    const auto replacement = replaceText->text();
    auto fl = flags();
    auto c = ed->textCursor();
    int count = 0;
    int start = all ? lo : c.selectionStart();
    if (all)
        c.beginEditBlock();
    while (start >= lo && start < hi) {
        auto m = doc->find(term, start, fl);
        if (m.isNull() || m.selectionEnd() > hi)
            break;
        if (!all && (m.selectionStart() != c.selectionStart() || m.selectionEnd() != c.selectionEnd()))
            break;
        const int oldEnd = m.selectionEnd();
        m.insertText(replacement);
        ++count;
        start = m.position();
        hi += start - oldEnd;
        if (!all) {
            ed->setTextCursor(m);
            break;
        }
    }
    if (all)
        c.endEditBlock();
    if (limited) {
        scope.setPosition(lo);
        scope.setPosition(hi, QTextCursor::KeepAnchor);
    }
    if (!all)
        find();
    else
        statusBar()->showMessage(t("replaced", QString::number(count)), 3000);
    findDelay.start();
}

// Search one tab at a time. Inactive snapshots are read by a worker without
// instantiating their document contents or changing the selected tab.
void Window::searchTabs() {
    QDialog dialog(this);
    dialog.setWindowTitle(t("find_tabs").remove("…"));
    dialog.resize(480, 340);
    QVBoxLayout layout(&dialog);
    QLineEdit input;
    input.setPlaceholderText(t("find_ph"));
    QListWidget results;
    QLabel status;
    layout.addWidget(&input);
    layout.addWidget(&results);
    layout.addWidget(&status);
    QTimer debounce;
    debounce.setSingleShot(true);
    debounce.setInterval(200);
    QFutureWatcher<int> watcher;
    int index = 0, failures = 0;
    QString term;
    QString key, label;
    std::function<void()> next = [&] {
        if (index >= tabs->count()) {
            status.setText(failures          ? t("search_fail", QString::number(failures))
                           : results.count() ? QString()
                                             : t("not_found", term));
            return;
        }
        auto ed = at(index++);
        label = QString::number(index) + "   " + title(ed);
        key = ed->key;
        bool deferred = !ed->deferred.isEmpty();
        auto text = deferred ? QString() : ed->toPlainText();
        QString draft = dir + "/" + key + ".txt";
        watcher.setFuture(
            QtConcurrent::run([text, term, deferred, draft, path = ed->path, dirty = ed->dirty()] {
                auto count = [&](const QString &s) {
                    qsizetype pos = 0;
                    int hits = 0;
                    while ((pos = s.indexOf(term, pos, Qt::CaseInsensitive)) != -1) {
                        ++hits;
                        pos += term.size();
                    }
                    return hits;
                };
                if (!deferred)
                    return count(text);
                if (QFile::exists(draft)) {
                    QFile file(draft);
                    if (QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly))
                        return -1;
                    auto data = file.readAll();
                    if (file.error() != QFileDevice::NoError || !data.isValidUtf8())
                        return -1;
                    return count(QString::fromUtf8(data));
                }
                Document doc;
                QString error;
                if (dirty || !QFileInfo(path).isFile() || !readDocument(path, doc, error))
                    return -1;
                return count(doc.text);
            }));
    };
    connect(&input, &QLineEdit::textChanged, &dialog, [&] {
        results.clear();
        status.clear();
        debounce.start();
    });
    connect(&debounce, &QTimer::timeout, &dialog, [&] {
        if (watcher.isRunning()) {
            debounce.start();
            return;
        }
        term = input.text();
        if (term.isEmpty())
            return;
        index = failures = 0;
        status.setText(t("search_busy"));
        next();
    });
    connect(&watcher, &QFutureWatcher<int>::finished, &dialog, [&] {
        if (term != input.text() || debounce.isActive())
            return;
        const auto n = watcher.result();
        if (n < 0)
            ++failures;
        if (n > 0) {
            auto item = new QListWidgetItem(label + "    (" + QString::number(n) + ")", &results);
            item->setData(Qt::UserRole, key);
            if (results.count() == 1)
                results.setCurrentRow(0);
        }
        next();
    });
    auto accept = [&] {
        if (results.currentItem())
            dialog.accept();
    };
    connect(&results, &QListWidget::itemActivated, &dialog, accept);
    connect(&input, &QLineEdit::returnPressed, &dialog, accept);
    input.setText(findText->text());
    input.selectAll();
    if (dialog.exec() != QDialog::Accepted || !results.currentItem())
        return;
    auto id = results.currentItem()->data(Qt::UserRole).toString();
    for (int i = 0; i < tabs->count(); ++i)
        if (at(i)->key == id) {
            tabs->setCurrentIndex(i);
            showFind(false);
            findText->setText(term);
            matchCase->setChecked(false);
            whole->setChecked(false);
            current()->moveCursor(QTextCursor::Start);
            find();
            break;
        }
}
