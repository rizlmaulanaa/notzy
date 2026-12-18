// This harness is never linked into the editor.
#include "window.h"
#include <QtWidgets>
#include <iostream>

#define CHECK(expr)                                                                                     \
    do {                                                                                                \
        if (!(expr))                                                                                    \
            qFatal("Failed at line %d: %s", __LINE__, #expr);                                           \
    } while (false)

static void checkEditor(const QString &dir) {
    QString err;
    const auto path = dir + "/doc.txt";
    for (const QByteArray &sample : {QByteArray("\x80\x93\x94"), QByteArray("\x81\xe9")}) {
        CHECK(atomicWrite(path, sample, err));
        Document legacy;
        CHECK(readDocument(path, legacy, err));
        QByteArray data;
        CHECK(encodeDocument(legacy, data, err) && data == sample);
        legacy.text += "😀";
        CHECK(!encodeDocument(legacy, data, err));
    }
    for (QString encoding : {"UTF-8", "UTF-8 BOM", "UTF-16 LE", "UTF-16 BE"}) {
        Document in{"Cat😀\nnext", encoding, true, {}}, out;
        QByteArray bytes;
        CHECK(encodeDocument(in, bytes, err));
        CHECK(atomicWrite(path, bytes, err));
        CHECK(readDocument(path, out, err));
        CHECK(out.encoding == encoding && out.crlf && in.text == out.text);
        QString invalid = "old";
        CHECK(!atomicWrite(path, "lost", err, &invalid));
        CHECK(readDocument(path, out, err) && out.text == in.text);
    }
    QString key;
    {
        Window w(dir);
        CHECK(w.open(path));
        auto ed = w.current();
        ed->insertPlainText("hi");
        CHECK(w.save(ed));
        Document saved;
        CHECK(readDocument(path, saved, err) && saved.text == "hiCat😀\nnext" && saved.crlf);
        CHECK(saved.encoding == "UTF-16 BE");
        auto d = w.newTab();
        key = d->key;
        d->insertPlainText("abc😀");
        CHECK(d->characters(0, 5) == 4);
        d->undo();
        CHECK(d->characters(0, 0) == 0);
        d->redo();
        w.changeZoom(2);
        CHECK(w.store());
        auto cache = dir + "/" + key + ".txt";
        auto before = stamp(cache);
        auto tab = w.findChild<QTabBar *>();
        tab->moveTab(1, 0);
        CHECK(w.current() == d);
        ed->insertPlainText("2");
        CHECK(w.store() && stamp(cache) == before);
    }
    CHECK(atomicWrite(dir + "/session.json", "{", err));
    {
        Window w(dir);
        auto ed = w.current();
        CHECK(ed && ed->key == key && ed->zoom == 2 && ed->textCursor().position() == 5);
        CHECK(ed->toPlainText() == "abc😀");
        CHECK(w.store());
    }
    CHECK(atomicWrite(dir + "/session.json", "{", err));
    CHECK(atomicWrite(dir + "/session.json.bak", "null", err));
    auto broken = dir + "/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.txt";
    CHECK(atomicWrite(broken, "\xff", err));
    {
        Window w(dir);
        CHECK(w.findChild<QTabBar *>()->count() == 2);
        CHECK(w.store() && QFile::exists(broken));
        CHECK(QFile::exists(dir + "/" + key + ".txt"));
    }
}

static void checkStartup(const QString &root) {
    auto session = root + "/notzy/session";
    CHECK(QDir().mkpath(session));
    {
        Window w(session);
        w.resize(701, 445);
        w.show();
        w.current()->insertPlainText("background 😀");
        w.newTab()->insertPlainText("active");
        CHECK(w.store());
    }
    {
        Window w(session);
        w.show();
        QApplication::processEvents();
        CHECK(w.size() == QSize(701, 445));
        CHECK(w.current()->toPlainText() == "active");
        auto bar = w.findChild<QTabBar *>();
        auto other = static_cast<Editor *>(bar->tabData(0).value<QObject *>());
        CHECK(other->document()->isEmpty() && !other->deferred.isEmpty());
        CHECK(w.store());
        bar->setCurrentIndex(0);
        CHECK(w.current()->toPlainText() == "background 😀");
        CHECK(w.current()->textCursor().position() == 13);
        w.resize(721, 467);
        CHECK(w.close());
    }
    {
        Window w(session);
        CHECK(w.size() == QSize(721, 467));
        CHECK(w.current()->toPlainText() == "background 😀");
        CHECK(w.store());
    }
}

static void checkAutosave(const QString &dir) {
    CHECK(QDir().mkpath(dir));
    Window w(dir);
    auto ed = w.current();
    ed->insertPlainText("draft");
    QEventLoop loop;
    QTimer::singleShot(1150, &loop, &QEventLoop::quit);
    loop.exec();
    QFile f(dir + "/" + ed->key + ".txt");
    CHECK(f.open(QIODevice::ReadOnly) && f.readAll() == "draft");
    f.close();
    ed->insertPlainText(" at exit");
    CHECK(w.close());
    CHECK(f.open(QIODevice::ReadOnly) && f.readAll() == "draft at exit");
}

// Drive the same menus and dialogs used by the application.
static void waitMs(int ms = 250) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}
static void menuItem(QTabBar *bar, int index, QString prefix) {
    auto point = bar->tabRect(index).center();
    QTimer::singleShot(0, [prefix] {
        auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        CHECK(menu);
        for (auto action : menu->actions())
            if (action->text().startsWith(prefix)) {
                CHECK(action->isEnabled());
                menu->hide();
                action->trigger();
                return;
            }
        CHECK(false);
    });
    bar->customContextMenuRequested(point);
}
static void choice(QMessageBox::StandardButton button) {
    auto m = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    CHECK(m);
    m->button(button)->click();
}
static void checkTabs(const QString &dir) {
    CHECK(QDir().mkpath(dir));
    {
        Window w(dir);
        w.show();
        auto bar = w.findChild<QTabBar *>();
        auto draft = w.current();
        draft->insertPlainText("  \n  Rencana: Q1 rapat/2027?  \ncatatan");
        waitMs();
        CHECK(bar->tabText(0) == "Rencana: Q1 •");
        CHECK(w.windowTitle() == "Rencana: Q1 • — Notzy");
        CHECK(bar->tabToolTip(0).contains("rapat/2027?"));
        QTimer::singleShot(0, [] {
            auto dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            CHECK(dialog && dialog->selectedFiles().first().endsWith("/Rencana_ Q1 rapat_2027_.txt"));
            dialog->reject();
        });
        CHECK(!w.save(draft, true));
        CHECK(draft->path.isEmpty());
        w.findChild<QAction *>("duplicate")->trigger();
        auto copy = w.current();
        CHECK(copy != draft && copy->dirty() && copy->toPlainText() == draft->toPlainText());
        copy->setPlainText("Pinned tab with more words");
        copy->document()->setModified(true);
        menuItem(bar, 1, "Pin tab");
        CHECK(copy->pinned && bar->currentIndex() == 0);
        auto second = w.newTab();
        second->insertPlainText("Last draft");
        QTimer::singleShot(50, [] {
            choice(QMessageBox::Discard);
            QTimer::singleShot(50, [] { choice(QMessageBox::Cancel); });
        });
        menuItem(bar, 0, "Close all unpinned");
        CHECK(bar->count() == 3 && w.current() == second && draft->dirty());
        QTimer::singleShot(50, [] {
            choice(QMessageBox::Discard);
            QTimer::singleShot(50, [] { choice(QMessageBox::Discard); });
        });
        menuItem(bar, 0, "Close tabs to the right");
        CHECK(bar->count() == 1 && w.current() == copy);
        w.findChild<QAction *>("reopen")->trigger();
        CHECK(w.current()->toPlainText() == "Last draft" && w.current()->dirty());
        CHECK(w.store());
    }
    {
        Window w(dir);
        w.show();
        waitMs();
        auto bar = w.findChild<QTabBar *>();
        auto first = static_cast<Editor *>(bar->tabData(0).value<QObject *>());
        CHECK(!first->deferred.isEmpty() && first->pinned && bar->tabText(0) == "◆ Pinned tab •");
        QTimer::singleShot(0, [] {
            auto dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            CHECK(dlg);
            dlg->findChild<QLineEdit *>()->setText("PINNED");
            QTimer::singleShot(450, dlg, [dlg] {
                auto results = dlg->findChild<QListWidget *>();
                CHECK(results->count() == 1);
                dlg->accept();
            });
        });
        w.findChild<QAction *>("find_tabs")->trigger();
        CHECK(w.current() == first && first->textCursor().selectedText() == "Pinned");
        w.findChild<QAction *>("auto_titles")->trigger();
        CHECK(!bar->tabText(0).contains("Pinned"));
        CHECK(!bar->tabText(1).contains("Last draft"));
        CHECK(w.store());
        QFile file(dir + "/session.json");
        CHECK(file.open(QIODevice::ReadOnly));
        auto bytes = file.readAll();
        CHECK(!bytes.contains("Last draft") && !bytes.contains("Pinned tab"));
    }
}

static QJsonObject readPrefs(const QString &dir) {
    QFile file(dir + "/config/settings.json");
    CHECK(file.open(QIODevice::ReadOnly));
    return QJsonDocument::fromJson(file.readAll()).object();
}

static void checkSettingsFailure(const QString &dir) {
    CHECK(QDir().mkpath(dir));
    QString error;
    CHECK(atomicWrite(dir + "/session.json", R"({"tabs":[],"language":"id","opacity":80})", error));
    CHECK(atomicWrite(dir + "/config", "blocked", error));
    {
        Window w(dir);
        w.current()->insertPlainText("recover me");
        CHECK(!w.store());
    }
    CHECK(QFile::remove(dir + "/config"));
    Window w(dir);
    CHECK(w.current()->toPlainText() == "recover me");
    CHECK(w.store());
    CHECK(readPrefs(dir)["opacity"] == 80 && readPrefs(dir)["language"] == "id");
    CHECK(!readMetadata(dir + "/session.json").contains("opacity"));
}

static void checkSettings(const QString &dir) {
    CHECK(QDir().mkpath(dir));
    QString error;
    const auto file = dir + "/example.md";
    CHECK(atomicWrite(file, "disk", error));
    QString key;
    {
        Window w(dir);
        w.show();
        w.activateWindow();
        waitMs(60);
        CHECK(!w.findChild<QWidget *>("settingsPage"));
        auto view = w.menuBar()->actions().last()->menu();
        CHECK(view->title().remove('&') == "View");
        CHECK(view->actions().last()->objectName() == "settings");
        QStringList actions;
        for (auto button : w.findChild<QWidget *>("tabrow")->findChildren<QToolButton *>()) {
            if (auto action = button->defaultAction()) {
                actions << action->objectName();
                auto image = button->icon().pixmap(20).toImage();
                CHECK(!image.isNull() && image.pixelColor(0, 0).alpha() == 0);
                CHECK(image.pixelColor(image.width() / 2, image.height() / 2).alpha() == 0);
                CHECK(button->accessibleName() == action->text());
            }
        }
        CHECK(actions == QStringList({"undo", "redo", "save", "save_as"}));
        CHECK(w.open(file));
        w.current()->insertPlainText("edited ");
        auto note = w.newTab();
        key = note->key;
        note->insertPlainText("satu dua tiga");
        auto before = w.size();
        QKeyEvent settings(QEvent::KeyPress, Qt::Key_Comma, Qt::ControlModifier);
        QApplication::sendEvent(note, &settings);
        waitMs(50);
        auto page = w.findChild<QWidget *>("settingsPage");
        CHECK(page && page->isVisible() && w.size() == before);
        QKeyEvent add(QEvent::KeyPress, Qt::Key_N, Qt::ControlModifier);
        QApplication::sendEvent(QApplication::focusWidget(), &add);
        CHECK(w.current() == note);
        auto number = [page](const QString &key, int value) {
            page->findChild<QSpinBox *>(key)->setValue(value);
        };
        number("font_size", 20);
        CHECK(page->findChild<QLabel *>("fontPreview")->font().pointSize() == 20);
        CHECK(note->font().pointSize() != 20);
        number("title_words", 1);
        number("tab_width", 8);
        number("autosave", 400);
        page->findChild<QCheckBox *>("remember_size")->click();
        number("width", 710);
        number("height", 405);
        page->findChild<QCheckBox *>("restore_session")->click();
        page->findChild<QCheckBox *>("wrap")->click();
        page->findChild<QComboBox *>("language")->setCurrentIndex(1);
        page->findChild<QComboBox *>("theme")->setCurrentIndex(2);
        page->findChild<QPushButton *>("clearHistory")->click();
        page->findChild<QPushButton *>("applySettings")->click();
        waitMs(60);
        CHECK(w.current() == note && note->toPlainText() == "satu dua tiga");
        CHECK(note->font().pointSize() == 20 && note->lineWrapMode() == Editor::NoWrap);
        CHECK(note->palette().color(QPalette::Text).lightness() > 150);
        CHECK(qAbs(note->tabStopDistance() - 8 * QFontMetricsF(note->font()).horizontalAdvance(' ')) <
              0.1);
        CHECK(w.findChild<QTabBar *>()->tabText(1) == "satu •");
        CHECK(w.findChild<QAction *>("settings")->text() == "Pengaturan");
        w.changeZoom(2);
        w.findChild<QAction *>("settings")->trigger();
        w.findChild<QSpinBox *>("padding")->setValue(10);
        w.findChild<QPushButton *>("applySettings")->click();
        CHECK(note->zoom == 2 && note->font().pointSize() == 22);
        CHECK(w.close());
        auto prefs = readPrefs(dir);
        CHECK(prefs["theme"] == "dark" && prefs["autosave"] == 400 && !prefs.contains("geometry"));
        CHECK(!prefs.contains("recent") && !prefs.contains("tabs"));
        CHECK(readMetadata(dir + "/session.json")["recent"].toArray().isEmpty());
    }
    CHECK(atomicWrite(dir + "/config/settings.json", "{", error));
    for (int i = 0; i < 2; ++i) {
        Window w(dir);
        CHECK(w.size() == QSize(710, 405));
        CHECK(w.findChild<QTabBar *>()->count() == 1 && w.current()->document()->isEmpty());
        CHECK(w.findChild<QAction *>("restore_drafts")->isVisible());
        CHECK(w.close());
        CHECK(QFile::exists(dir + "/" + key + ".txt"));
        CHECK(readMetadata(dir + "/session.json")["tabs"].toArray().size() == 3);
    }
    {
        Window w(dir);
        w.show();
        CHECK(w.open(file));
        CHECK(w.current()->toPlainText() == "edited disk");
        CHECK(w.findChild<QTabBar *>()->count() == 1);
        w.findChild<QAction *>("restore_drafts")->trigger();
        CHECK(w.current()->key == key && w.current()->toPlainText() == "satu dua tiga");
        CHECK(!w.findChild<QAction *>("restore_drafts")->isVisible());
        w.findChild<QAction *>("settings")->trigger();
        w.findChild<QPushButton *>("resetSettings")->click();
        w.activateWindow();
        waitMs(60);
        CHECK(w.isActiveWindow());
        QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(w.findChild<QPushButton *>("resetSettings"), &escape);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        waitMs(60);
        CHECK(!w.findChild<QWidget *>("settingsPage"));
        CHECK(w.store() && readPrefs(dir)["theme"] == "dark");
        w.findChild<QAction *>("settings")->trigger();
        w.findChild<QPushButton *>("resetSettings")->click();
        w.findChild<QPushButton *>("applySettings")->click();
        CHECK(w.close());
        CHECK(readPrefs(dir)["theme"] == "system" && readPrefs(dir)["restoreSession"].toBool());
    }
    {
        Window w(dir);
        CHECK(w.current()->key == key && w.current()->toPlainText() == "satu dua tiga");
        CHECK(w.findChild<QTabBar *>()->tabText(w.findChild<QTabBar *>()->currentIndex()) ==
              "satu dua •");
        CHECK(w.close());
    }
}

static void checkSearchAndRecent(const QString &dir) {
    CHECK(QDir().mkpath(dir));
    auto path = dir + "/a.txt";
    QString error;
    CHECK(atomicWrite(path, "one one ONE one", error));
    {
        Window w(dir);
        w.show();
        CHECK(w.open(path));
        auto ed = w.current();
        auto c = ed->textCursor();
        c.setPosition(4);
        c.setPosition(11, QTextCursor::KeepAnchor);
        ed->setTextCursor(c);
        w.showFind(true);
        auto bar = w.findChild<QWidget *>("findbar");
        bar->findChild<QCheckBox *>("selectionOnly")->click();
        auto lines = bar->findChildren<QLineEdit *>();
        lines[0]->setText("one");
        lines[1]->setText("q");
        waitMs();
        CHECK(ed->extraSelections().size() == 2);
        CHECK(bar->findChild<QLabel *>("matchCount")->text() == "2");
        bar->findChildren<QToolButton *>()[4]->click();
        CHECK(ed->toPlainText() == "one q q one");
        ed->undo();
        CHECK(ed->toPlainText() == "one one ONE one");
        CHECK(w.store());
    }
    {
        Window w(dir);
        w.show();
        auto bar = w.findChild<QTabBar *>();
        auto recent = w.findChild<QMenu *>("recent");
        recent->aboutToShow();
        CHECK(recent->actions().first()->data().toString() == path);
        recent->actions().first()->trigger();
        CHECK(bar->count() == 1);
        auto point = bar->tabRect(0).center();
        QMouseEvent click(QEvent::MouseButtonRelease, point, bar->mapToGlobal(point), Qt::MiddleButton,
                          Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(bar, &click);
        CHECK(w.current()->path.isEmpty());
        w.findChild<QAction *>("reopen")->trigger();
        CHECK(w.current()->path == path);
        recent->actions().last()->trigger();
        CHECK(w.store());
        auto state = readMetadata(dir + "/session.json");
        CHECK(!readPrefs(dir)["rememberRecent"].toBool(true) && !state.contains("rememberRecent") &&
              state["recent"].toArray().isEmpty());
    }
}

static QTextCharFormat displayedFormat(Editor *ed, int pos) {
    auto block = ed->document()->findBlock(pos);
    CHECK(block.isValid() && block.layout());
    const int offset = pos - block.position();
    for (const auto &range : block.layout()->formats())
        if (range.start <= offset && offset < range.start + range.length)
            return range.format;
    return {};
}

static void checkFormatting(const QString &dir) {
    CHECK(QDir().mkpath(dir));
    auto path = dir + "/formatted.md";
    QString error;
    const QString text = "*tebal* _miring_ ++garis bawah++ *_gabung_* snake_case_id";
    CHECK(atomicWrite(path, text.toUtf8(), error));
    auto space = [](Editor *ed) {
        QKeyEvent event(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, " ");
        QApplication::sendEvent(ed, &event);
    };
    {
        Window w(dir);
        w.show();
        w.activateWindow();
        CHECK(w.open(path));
        auto ed = w.current();
        waitMs(80);
        CHECK(!ed->dirty() && !ed->document()->isUndoAvailable());
        CHECK(displayedFormat(ed, 2).fontWeight() == QFont::Bold);
        CHECK(displayedFormat(ed, text.indexOf("miring")).fontItalic());
        CHECK(displayedFormat(ed, text.indexOf("garis")).fontUnderline());
        const auto combined = displayedFormat(ed, text.indexOf("gabung"));
        CHECK(combined.fontItalic() && combined.fontWeight() == QFont::Bold);
        CHECK(!displayedFormat(ed, text.indexOf("case")).fontItalic());
        CHECK(ed->toPlainText() == text);
        ed->moveCursor(QTextCursor::End);
        ed->insertPlainText("\n'ls'");
        CHECK(ed->toPlainText().endsWith("\n'ls'"));
        CHECK(w.save(ed));
        QFile f(path);
        CHECK(f.open(QIODevice::ReadOnly) && f.readAll() == (text + "\n'ls'").toUtf8());

        auto draft = w.newTab();
        draft->insertPlainText("'ls");
        waitMs(40);
        CHECK(!displayedFormat(draft, 1).fontFixedPitch());
        draft->insertPlainText("'");
        CHECK(displayedFormat(draft, 1).fontFixedPitch());
        CHECK(displayedFormat(draft, 2).background().style() != Qt::NoBrush);
        CHECK(!displayedFormat(draft, 3).fontFixedPitch());
        draft->undo();
        // Qt can coalesce the whole word and closing quote into a single undo step.
        CHECK(draft->toPlainText().isEmpty() || draft->toPlainText() == "'ls");
        if (!draft->document()->isEmpty())
            CHECK(!displayedFormat(draft, 1).fontFixedPitch());
        draft->redo();
        CHECK(displayedFormat(draft, 1).fontFixedPitch());
        draft->insertPlainText(" don't can't 'git status' 'echo *test*' *ok* \\'literal\\' ");
        auto fmt = [draft](const QString &word) {
            auto index = draft->toPlainText().indexOf(word);
            CHECK(index >= 0);
            return displayedFormat(draft, index);
        };
        CHECK(!fmt("can").fontFixedPitch() && !fmt("literal").fontFixedPitch());
        CHECK(fmt("status").fontFixedPitch());
        CHECK(fmt("test").fontFixedPitch() && fmt("test").fontWeight() != QFont::Bold);
        CHECK(fmt("ok").fontWeight() == QFont::Bold);
        draft->selectAll();
        draft->insertPlainText("ls -la");
        draft->selectAll();
        QKeyEvent code(QEvent::KeyPress, Qt::Key_E, Qt::ControlModifier);
        QApplication::sendEvent(draft, &code);
        CHECK(draft->toPlainText() == "'ls -la'" && fmt("ls").fontFixedPitch());
        w.findChild<QAction *>("inline_code")->trigger();
        CHECK(draft->toPlainText() == "ls -la" && !fmt("ls").fontFixedPitch());
        draft->selectAll();
        for (QString literal : {"'b", "'i", "'u", "'bold", "'italic", "'underline"}) {
            draft->insertPlainText(literal);
            space(draft);
            CHECK(draft->toPlainText().endsWith(literal + " "));
        }
        w.findChild<QAction *>("underline")->trigger();
        draft->insertPlainText("deadline");
        w.findChild<QAction *>("underline")->trigger();
        draft->insertPlainText(" hari ini");
        CHECK(draft->toPlainText().endsWith("++deadline++ hari ini"));
        w.findChild<QAction *>("italic")->trigger();
        w.findChild<QAction *>("italic")->trigger();
        CHECK(draft->toPlainText().endsWith("++deadline++ hari ini"));
        draft->insertPlainText("don't 'abc x'b");
        space(draft);
        CHECK(draft->toPlainText().endsWith("don't 'abc x'b "));
        draft->selectAll();
        draft->insertPlainText("  teks 😀\n\nlagi ");
        draft->selectAll();
        QKeyEvent bold(QEvent::KeyPress, Qt::Key_B, Qt::ControlModifier);
        QApplication::sendEvent(draft, &bold);
        CHECK(draft->toPlainText() == "  *teks 😀*\n\n*lagi* ");
        w.findChild<QAction *>("bold")->trigger();
        CHECK(draft->toPlainText() == "  teks 😀\n\nlagi ");
        draft->undo();
        CHECK(draft->toPlainText() == "  *teks 😀*\n\n*lagi* ");
        draft->setReadOnly(true);
        w.findChild<QAction *>("underline")->trigger();
        CHECK(draft->toPlainText() == "  *teks 😀*\n\n*lagi* ");
        draft->setReadOnly(false);
        CHECK(w.close());
    }
    {
        Window w(dir);
        w.show();
        waitMs(60);
        CHECK(displayedFormat(w.current(), 3).fontWeight() == QFont::Bold);
        CHECK(w.open(path));
        auto ed = w.current();
        waitMs(60);
        CHECK(!ed->dirty() && displayedFormat(ed, 2).fontWeight() == QFont::Bold);
        CHECK(displayedFormat(ed, text.size() + 2).fontFixedPitch());
        w.findChild<QAction *>("settings")->trigger();
        w.findChild<QCheckBox *>("formatting")->click();
        w.findChild<QPushButton *>("applySettings")->click();
        waitMs(60);
        CHECK(displayedFormat(ed, 2).fontWeight() != QFont::Bold && !ed->dirty());
        CHECK(!displayedFormat(ed, text.size() + 2).fontFixedPitch());
        CHECK(w.close());
    }
    {
        Window w(dir);
        auto ed = w.current();
        CHECK(!w.findChild<QAction *>("underline")->isEnabled());
        ed->moveCursor(QTextCursor::End);
        ed->insertPlainText("\n'b");
        space(ed);
        CHECK(ed->toPlainText().endsWith("\n'b "));
        CHECK(w.close());
    }
}

static void checkKeys(const QString &dir) {
    CHECK(QDir().mkpath(dir));
    Window w(dir);
    w.show();
    w.activateWindow();
    waitMs(60);
    auto press = [&](int key, bool shift = false) {
        auto mods = Qt::ControlModifier | (shift ? Qt::ShiftModifier : Qt::NoModifier);
        QKeyEvent evt(QEvent::KeyPress, key, mods);
        QApplication::sendEvent(w.current(), &evt);
        QApplication::processEvents();
    };
    auto original = w.current();
    auto bar = w.findChild<QTabBar *>();
    original->insertPlainText("  satu\t  dua   tiga empat");
    waitMs();
    CHECK(bar->tabText(0) == "satu dua •");
    original->selectAll();
    original->insertPlainText(QString(32, 's'));
    waitMs();
    CHECK(bar->tabText(0) == QString(13, 's') + "… •");
    original->selectAll();
    original->insertPlainText(QString(12, 'a') + "😀zz");
    waitMs();
    CHECK(bar->tabText(0) == QString(12, 'a') + "😀… •");
    press(Qt::Key_T);
    CHECK(bar->count() == 2);
    auto blank = w.current();
    press(Qt::Key_1);
    CHECK(w.current() == original);
    press(Qt::Key_9);
    CHECK(w.current() == blank);
    press(Qt::Key_W);
    CHECK(w.current() == original && bar->count() == 1);
    press(Qt::Key_D, true);
    CHECK(w.current() != original && w.current()->dirty());
    QTimer::singleShot(0, [] { choice(QMessageBox::Discard); });
    press(Qt::Key_W);
    CHECK(bar->count() == 1);
    CHECK(w.findChild<QAction *>("reopen")->isEnabled());
    w.activateWindow();
    waitMs(60);
    CHECK(w.isActiveWindow());
    press(Qt::Key_T, true);
    CHECK(bar->count() == 2);
    CHECK(w.current()->toPlainText() == original->toPlainText());
    CHECK(w.close());
}

int main(int argc, char **argv) {
    QApplication a(argc, argv);
    QTemporaryDir tmp;
    CHECK(tmp.isValid());
    checkEditor(tmp.path());
    checkTabs(tmp.path() + "/tabs");
    checkSettingsFailure(tmp.path() + "/blocked");
    checkSettings(tmp.path() + "/settings");
    checkFormatting(tmp.path() + "/format");
    checkKeys(tmp.path() + "/keys");
    checkSearchAndRecent(tmp.path() + "/search");
    checkAutosave(tmp.path() + "/autosave");
    checkStartup(tmp.path() + "/test");
    Window w(tmp.path() + "/test/notzy/session");
    w.newTab()->insertPlainText("Meeting notes");
    w.setLanguage("id");
    w.showFind(true);
    w.show();
    a.processEvents();
    w.current()->moveCursor(QTextCursor::Start);
    auto lines = w.findChild<QWidget *>("findbar")->findChildren<QLineEdit *>();
    lines[0]->setText("meeting");
    lines[1]->setText("Planning");
    auto buttons = w.findChild<QWidget *>("findbar")->findChildren<QToolButton *>();
    buttons[1]->click();
    buttons[3]->click();
    CHECK(w.current()->toPlainText() == "Planning notes");
    CHECK(w.close());
}
