#pragma once
#include "storage.h"
#include <QFuture>
#include <QFutureWatcher>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QSet>
#include <QTimer>

class QTabBar;
class QStackedWidget;
class QHBoxLayout;
class QLineEdit;
class QLabel;
class QToolButton;
class QCheckBox;

class Editor : public QPlainTextEdit {
  public:
    Editor(const QString &text, const QFont &font, bool wrap);
    QJsonObject deferred;
    QString key, path, encoding = "UTF-8", diskStamp;
    int zoom = 0;
    bool crlf = false, pending = true;
    bool dirty() const;
    int characters(int start, int end) const;

  private:
    QList<int> pairs;
    void track(int pos, int removed, int added);
};

class Window : public QMainWindow {
  public:
    explicit Window(const QString &session);
    Editor *current() const;
    Editor *newTab(const QString &text = {}, const QString &path = {}, bool select = true);
    bool open(const QString &path);
    void requestOpen(const QString &path);
    bool busy() const { return !opening.isEmpty(); }
    bool store();
    bool save(Editor *ed, bool as = false);
    void updateStatus();
    void showFind(bool replace);
    void changeZoom(int delta);
    void setLanguage(const QString &code);

  protected:
    void closeEvent(QCloseEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

  private:
    QString dir, language = "en", lastError;
    QByteArray lastState;
    QJsonObject strings;
    QSet<QString> cached, opening;
    QFutureWatcher<QString> writer;
    bool writing = false;
    QHash<QString, int> revisions;
    QSet<QString> previousIds, writtenIds;
    QByteArray writtenState;
    bool restoring = false;
    QTimer idle, deadline;
    QFont editorFont{"Noto Sans Mono", 11};
    int opacity = 55;
    bool translucent = true, wrap = true, showStatus = true;
    QTabBar *tabs;
    QStackedWidget *stack;
    QToolButton *plus, *replaceOne, *replaceAll;
    QWidget *findBar, *shadow, *stackBox;
    QLineEdit *findText, *replaceText;
    QCheckBox *matchCase, *whole;
    QHBoxLayout *quick;
    QLabel *pos, *chars, *zoom, *eol, *encoding;
    QString t(const QString &key, const QString &arg0 = {}, const QString &arg1 = {}) const;
    Editor *at(int index) const;
    void buildMenus();
    void buildFind();
    void styleWindow();
    void refresh();
    void activate();
    void closeTab(int i);
    void remove(int i);
    void find(bool backward = false);
    void replace(bool all);
    QTextDocument::FindFlags flags() const;
    void setOpacity();
    void load();
    void autoStore();
    bool writeSession(bool background);
    bool finishWrite();
    bool materialize(Editor *ed);
    void opened(const QString &path, const Document &doc);
    bool selectPath(const QString &path);
    QString title(Editor *ed) const;
};
