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
        CHECK(!state["rememberRecent"].toBool() && state["recent"].toArray().isEmpty());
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
    CHECK(w.findChild<QAction*>("reopen")->isEnabled());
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
