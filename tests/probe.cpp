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
        CHECK(w.size() == QSize(701,445));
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

int main(int argc, char **argv) {
    QApplication a(argc, argv);
    QTemporaryDir tmp;
    CHECK(tmp.isValid());
    checkEditor(tmp.path());
    checkAutosave(tmp.path() + "/autosave");
    checkStartup(tmp.path() + "/test");
    Window w(tmp.path()+"/test/notzy/session");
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
    CHECK(w.current()->toPlainText()=="Planning notes");
    CHECK(w.close());
}
