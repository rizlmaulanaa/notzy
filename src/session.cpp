#include "window.h"
#include <QtConcurrentRun>
#include <QtWidgets>

void Window::remove(int i) {
    auto ed = at(i);
    tabs->removeTab(i);
    stack->removeWidget(ed);
    ed->deleteLater();
}

bool Window::selectPath(const QString &path) {
    for (int i = 0; i < tabs->count(); ++i)
        if (at(i)->path == path) {
            tabs->setCurrentIndex(i);
            remember(path);
            return true;
        }
    for (int i = 0; i < parked.size(); ++i) {
        if (parked.at(i).toObject()["path"] == path) {
            auto item = parked.takeAt(i).toObject();
            restoreAction->setVisible(!parked.isEmpty());
            auto blank = current();
            auto ed = addDeferred(item);
            tabs->setCurrentIndex(indexOf(ed));
            removePlaceholder(blank);
            arrangePins();
            remember(path);
            return true;
        }
    }
    return false;
}

// Large reads and decoding run off the GUI thread. Only the GUI thread creates widgets.
void Window::requestOpen(const QString &file) {
    const auto path = canonical(file);
    if (opening.contains(path) || selectPath(path))
        return;
    const QFileInfo info(path);
    if (info.exists() && !info.isFile()) {
        QMessageBox::warning(this, "Notzy", t("cant_open", path, "Not a regular file"));
        return;
    }
    if (info.size() < 1024 * 1024) {
        open(path);
        return;
    }
    struct Result {
        Document doc;
        QString error;
    };
    opening.insert(path);
    auto watcher = new QFutureWatcher<Result>(this);
    statusBar()->showMessage((prefs.language == "id" ? "Membuka " : "Opening ") + info.fileName() + "…");
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, path] {
        auto result = watcher->result();
        watcher->deleteLater();
        opening.remove(path);
        if (opening.isEmpty())
            statusBar()->clearMessage();
        if (!result.error.isEmpty()) {
            QMessageBox::warning(this, "Notzy", t("cant_open", path, result.error));
        } else if (!selectPath(path)) {
            opened(path, result.doc);
        }
    });
    watcher->setFuture(QtConcurrent::run([path] {
        Result result;
        readDocument(path, result.doc, result.error);
        return result;
    }));
}

bool Window::open(const QString &file) {
    auto path = canonical(file);
    if (selectPath(path))
        return true;
    Document doc;
    QString error;
    if (QFile::exists(path) && !readDocument(path, doc, error)) {
        QMessageBox::warning(this, "Notzy", t("cant_open", path, error));
        return false;
    }
    opened(path, doc);
    return true;
}

void Window::removePlaceholder(Editor *ed) {
    if (ed && !ed->pinned && ed->deferred.isEmpty() && ed->path.isEmpty() && ed->document()->isEmpty())
        remove(indexOf(ed));
}

void Window::opened(const QString &path, const Document &doc) {
    removePlaceholder(current());
    auto ed = newTab(doc.text, path);
    ed->encoding = doc.encoding;
    ed->crlf = doc.crlf;
    ed->diskStamp = doc.stamp;
    remember(path);
    updateStatus();
    store();
}

bool Window::save(Editor *ed, bool as) {
    if (!materialize(ed))
        return false;
    auto target = ed->path;
    if (target.isEmpty() || as) {
        if (target.isEmpty())
            target = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                         .filePath(suggestedName(ed));
        target = QFileDialog::getSaveFileName(this, t("save_as"), target, t("text_files"));
        if (target.isEmpty())
            return false;
    }
    bool same = target == ed->path;
    target = canonical(target);
    for (int i = 0; i < tabs->count(); ++i)
        if (at(i) != ed && at(i)->path == target) {
            QMessageBox::warning(this, "Notzy", t("in_use"));
            return false;
        }
    for (const auto &entry : std::as_const(parked))
        if (entry.toObject()["path"] == target) {
            QMessageBox::warning(this, "Notzy", t("parked_conflict"));
            return false;
        }
    auto expected = stamp(target);
    if ((same || target == ed->path) && expected != ed->diskStamp &&
        QMessageBox::warning(this, "Notzy", t("conflict", target),
                             QMessageBox::Yes | QMessageBox::Cancel,
                             QMessageBox::Cancel) != QMessageBox::Yes)
        return false;
    QString error;
    QByteArray data;
    if (!encodeDocument({ed->toPlainText(), ed->encoding, ed->crlf, {}}, data, error) ||
        !atomicWrite(target, data, error, &expected)) {
        QMessageBox::warning(this, "Notzy", t("cant_save", target, error));
        return false;
    }
    ed->path = target;
    ed->heading.clear();
    remember(target);
    ed->diskStamp = stamp(target);
    ed->document()->setModified(false);
    refresh();
    store();
    return true;
}

// The worker owns text copies and paths only. Never access a QWidget off thread.
struct Snapshot {
    QString dir;
    QHash<QString, QString> drafts;
    QString configDir;
    QByteArray metadata, settings;
    QSet<QString> obsolete;
    QString write() const {
        QString error;
        for (auto it = drafts.cbegin(); it != drafts.cend(); ++it)
            if (!atomicWrite(dir + "/" + it.key() + ".txt", it.value().toUtf8(), error))
                return error;
        QString configError;
        if (!settings.isEmpty()) {
            auto path = configDir + "/settings.json";
            if (!QDir().mkpath(configDir))
                configError = configDir;
            else if (!atomicWrite(path, settings, configError) ||
                     !atomicWrite(path + ".bak", settings, configError))
                configError = path + " — " + configError;
        }
        // Keep the old, combined format until migration succeeds. Draft
        // recovery must still work with an unwritable configuration directory.
        auto index = metadata;
        if (!configError.isEmpty() && !metadata.isEmpty() &&
            !QFile::exists(configDir + "/settings.json")) {
            auto combined = QJsonDocument::fromJson(settings).object();
            const auto session = QJsonDocument::fromJson(metadata).object();
            for (auto it = session.begin(); it != session.end(); ++it)
                combined.insert(it.key(), it.value());
            index = QJsonDocument(combined).toJson();
        }
        if (!index.isEmpty() && (!atomicWrite(dir + "/session.json", index, error) ||
                                 !atomicWrite(dir + "/session.json.bak", index, error)))
            return error;
        for (const auto &id : obsolete) {
            QFile f(dir + "/" + id + ".txt");
            if (f.exists() && !f.remove())
                return f.errorString();
        }
        return configError;
    }
};

void Window::autoStore() {
    if (writing) {
        idle.start();
        return;
    }
    writeSession(true);
}

bool Window::store() {
    // Explicit saves and exit must wait for earlier work before committing.
    if (writing)
        finishWrite();
    return writeSession(false);
}

bool Window::finishWrite() {
    auto error = writer.result();
    writing = false;
    if (!error.isEmpty()) {
        lastError = error;
        lastState.clear();
        lastSettings.clear();
        statusBar()->showMessage(t("session_error", lastError));
        deadline.start();
        return false;
    }
    if (!lastError.isEmpty())
        statusBar()->clearMessage();
    lastError.clear();
    lastState = writtenState;
    lastSettings = writtenSettings;
    for (const auto &key : previousIds - writtenIds)
        cached.remove(key);
    cached.unite(writtenIds);
    for (int i = 0; i < tabs->count(); ++i) {
        auto ed = at(i);
        if (revisions.contains(ed->key) && revisions.value(ed->key) == ed->document()->revision())
            ed->pending = false;
    }
    return true;
}

bool Window::writeSession(bool background) {
    idle.stop();
    deadline.stop();
    QJsonArray entries;
    Snapshot snap;
    snap.dir = dir;
    previousIds = cached;
    writtenIds.clear();
    revisions.clear();
    for (int i = 0; i < tabs->count(); ++i) {
        auto ed = at(i);
        if (!ed->deferred.isEmpty()) {
            // The snapshot remains the source of truth until this tab is opened.
            auto item = ed->deferred;
            item["pinned"] = ed->pinned;
            if (!prefs.autoTitles)
                item.remove("title");
            entries.append(item);
            if (cached.contains(ed->key))
                writtenIds.insert(ed->key);
            continue;
        }
        bool modified = ed->document()->isModified();
        if (modified || ed->path.isEmpty()) {
            writtenIds.insert(ed->key);
            if (ed->pending || !cached.contains(ed->key)) {
                snap.drafts.insert(ed->key, ed->toPlainText());
                revisions.insert(ed->key, ed->document()->revision());
            }
        }
        entries.append(
            QJsonObject{{"id", ed->key},
                        {"path", ed->path},
                        {"title", prefs.autoTitles && ed->path.isEmpty() ? ed->firstLine() : QString()},
                        {"pinned", ed->pinned},
                        {"modified", modified},
                        {"cursor", ed->textCursor().position()},
                        {"scroll", ed->verticalScrollBar()->value()},
                        {"zoom", ed->zoom},
                        {"encoding", ed->encoding},
                        {"crlf", ed->crlf},
                        {"stamp", ed->diskStamp}});
    }
    for (auto value : std::as_const(parked)) {
        auto item = value.toObject();
        item["parked"] = true;
        if (!prefs.autoTitles)
            item.remove("title");
        entries.append(item);
        writtenIds.insert(item["id"].toString());
    }
    QJsonObject state{{"tabs", entries},
                      {"current", tabs->currentIndex()},
                      {"recent", QJsonArray::fromStringList(recent)},
                      {"version", 3}};
    writtenSettings = prefs.serialize(prefs.rememberSize ? saveGeometry() : QByteArray());
    if (writtenSettings != lastSettings) {
        snap.configDir = configDir;
        snap.settings = writtenSettings;
    }
    writtenState = QJsonDocument(state).toJson();
    if (writtenState != lastState)
        snap.metadata = writtenState;
    snap.obsolete = cached - writtenIds;
    if (snap.drafts.isEmpty() && snap.obsolete.isEmpty() && snap.metadata.isEmpty() &&
        snap.settings.isEmpty())
        return true;
    writing = true;
    writer.setFuture(QtConcurrent::run([snap] { return snap.write(); }));
    return background || finishWrite();
}

void Window::load() {
    auto state = readMetadata(dir + "/session.json");
    bool recovery = state.isEmpty() && QFile::exists(dir + "/session.json");
    if (state.isEmpty())
        state = readMetadata(dir + "/session.json.bak");
    loadSettings(state);
    if (prefs.rememberRecent)
        for (const auto &value : state["recent"].toArray()) {
            auto path = value.toString();
            if (QDir::isAbsolutePath(path) && !recent.contains(path))
                recent.append(path);
            if (recent.size() == 20)
                break;
        }
    auto entries = state["tabs"].toArray();
    const int indexed = entries.size();
    QSet<QString> known;
    for (auto item : entries)
        known.insert(item.toObject()["id"].toString());
    const auto files = QDir(dir).entryInfoList({"*.txt"}, QDir::Files | QDir::NoSymLinks);
    for (const auto &file : files) {
        auto id = file.completeBaseName();
        if (validId(id) && !known.contains(id)) {
            QFile orphan(file.filePath());
            recovery = true;
            if (!orphan.open(QIODevice::ReadOnly) || !orphan.readAll().isValidUtf8() ||
                orphan.error() != QFileDevice::NoError)
                continue;
            entries.append(QJsonObject{{"id", id}, {"modified", true}});
        }
    }
    for (int i = 0; i < entries.size(); ++i) {
        auto item = entries.at(i).toObject();
        // Older Python sessions used codec names and a list of stat fields.
        // An unknown file stamp requires confirmation before an overwrite.
        if (item.contains("enc_label")) {
            item["encoding"] = item.take("enc_label");
            item["crlf"] = item.take("eol").toString() == "CRLF";
            item["stamp"] = "legacy";
        }
        auto key = item["id"].toString();
        auto path = item["path"].toString();
        auto draft = dir + "/" + key + ".txt";
        if (QFile::exists(draft) && !path.isEmpty() && !item["modified"].toBool()) {
            // Preserve both sides of an interrupted save.
            entries.append(
                QJsonObject{{"id", QUuid::createUuid().toString(QUuid::Id128)}, {"path", path}});
            path.clear();
            item["path"] = path;
            item["modified"] = true;
            recovery = true;
        }
        if (!QFile::exists(draft) && path.isEmpty()) {
            recovery = true;
            continue;
        }
        item.remove("parked");
        if (!prefs.restoreSession && i < indexed && !recovery) {
            // Keep only drafts. Clean files can be opened from disk.
            QFileInfo info(draft);
            if (!path.isEmpty() && !item["modified"].toBool())
                continue;
            if (path.isEmpty() && !item["pinned"].toBool() && info.isFile() && !info.isSymLink() &&
                info.size() == 0) {
                cached.insert(key); // retire this empty placeholder after the index is committed
                continue;
            }
            parked.append(item);
            continue;
        }
        addDeferred(item);
    }
    if (tabs->count()) {
        QSignalBlocker blocker(tabs);
        tabs->setCurrentIndex(qBound(0, state["current"].toInt(), tabs->count() - 1));
        blocker.unblock();
        arrangePins();
        activate();
    }
    if (recovery)
        statusBar()->showMessage(t("recovery", dir));
}

Editor *Window::addDeferred(const QJsonObject &item) {
    QScopedValueRollback<bool> guard(restoring, true);
    auto ed = newTab({}, item["path"].toString(), false);
    ed->key = item["id"].toString();
    ed->pinned = item["pinned"].toBool();
    ed->heading = prefs.autoTitles ? item["title"].toString() : QString();
    ed->deferred = item;
    ed->pending = false;
    return ed;
}

void Window::restoreDrafts() {
    if (parked.isEmpty())
        return;
    auto blank = current();
    const int first = tabs->count();
    for (const auto &value : std::as_const(parked))
        addDeferred(value.toObject());
    parked = {};
    restoreAction->setVisible(false);
    tabs->setCurrentIndex(first);
    removePlaceholder(blank);
    arrangePins();
    refresh();
    store();
}

bool Window::materialize(Editor *ed) {
    if (ed->deferred.isEmpty())
        return true;
    const auto item = ed->deferred;
    const auto draft = dir + "/" + ed->key + ".txt";
    const bool hasDraft = QFile::exists(draft);
    Document doc;
    QString error;
    if (hasDraft) {
        QFile f(draft);
        if (QFileInfo(f).isSymLink() || !f.open(QIODevice::ReadOnly))
            error = f.errorString();
        else {
            auto bytes = f.readAll();
            if (f.error() != QFileDevice::NoError || !bytes.isValidUtf8())
                error = t("recovery", dir);
            else
                doc.text = QString::fromUtf8(bytes);
        }
        doc.encoding = item["encoding"].toString("UTF-8");
        doc.crlf = item["crlf"].toBool();
        doc.stamp = item["stamp"].toString();
    } else if (item["modified"].toBool() || ed->path.isEmpty()) {
        error = t("recovery", dir);
    } else {
        readDocument(ed->path, doc, error);
    }
    if (!error.isEmpty()) {
        ed->setReadOnly(true);
        ed->setPlaceholderText(t("cant_open", title(ed), error));
        return false;
    }
    if (hasDraft)
        cached.insert(ed->key);
    ed->setReadOnly(false);
    ed->setPlaceholderText({});
    ed->deferred = {};
    ed->encoding = doc.encoding;
    ed->crlf = doc.crlf;
    ed->diskStamp = doc.stamp;
    ed->setPlainText(doc.text);
    ed->pending = false;
    ed->document()->setModified(hasDraft && (!ed->path.isEmpty() || !doc.text.isEmpty()));
    ed->zoom = qBound(-8, item["zoom"].toInt(), 40);
    ed->zoomIn(ed->zoom);
    updateTabWidth(ed);
    auto c = ed->textCursor();
    c.setPosition(qBound(0, item["cursor"].toInt(), ed->document()->characterCount() - 1));
    ed->setTextCursor(c);
    QTimer::singleShot(0, ed,
                       [ed, s = item["scroll"].toInt()] { ed->verticalScrollBar()->setValue(s); });
    return true;
}

void Window::closeEvent(QCloseEvent *e) {
    while (!store()) {
        deadline.stop();
        auto choice = QMessageBox::warning(
            this, "Notzy", t("session_error", lastError) + "\n" + t("close_error"),
            QMessageBox::Retry | QMessageBox::Cancel | QMessageBox::Discard, QMessageBox::Cancel);
        if (choice == QMessageBox::Discard)
            break;
        if (choice != QMessageBox::Retry) {
            deadline.start();
            e->ignore();
            return;
        }
    }
    e->accept();
}
