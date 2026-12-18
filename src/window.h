#pragma once
#include "storage.h"
#include <QFuture>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QSet>
#include <QTimer>

class QMenu;
class QTabBar;
class QStackedWidget;
class QHBoxLayout;
class QLineEdit;
class QLabel;
class QToolButton;
class QCheckBox;
class QSyntaxHighlighter;

class Editor : public QPlainTextEdit {
  public:
    Editor(const QString &text, const QFont &font, bool wrap, bool formatting);
    void setFormatting(bool enabled);
    void toggleFormat(const QString &marker);
    QJsonObject deferred;
    QString heading;
    bool pinned = false;
    bool headingChanged = true;
    QString firstLine();
    QString key, path, encoding = "UTF-8", diskStamp;
    int zoom = 0;
    bool crlf = false, pending = true;
    bool dirty() const;
    int characters(int start, int end) const;

  private:
    bool formatting;
    QSyntaxHighlighter *preview = nullptr;
    void checkFormatting(QStringView text);
    QList<int> pairs;
    void track(int pos, int removed, int added);
};

struct Preferences {
    QString language = "en", theme = "system";
    QFont editorFont{"Noto Sans Mono", 11};
    int opacity = 55, titleWords = 2, titleLength = 14, tabWidth = 4, padding = 6, autosave = 800;
    int width = 887, height = 505;
    bool translucent = true, wrap = true, showStatus = true, formatting = true;
    bool autoTitles = true, rememberRecent = true, onTop = false;
    bool restoreSession = true, rememberSize = true;
    static Preferences fromJson(const QJsonObject &data);
    QByteArray serialize(const QByteArray &geometry) const;
};

class Window : public QMainWindow {
  public:
    explicit Window(const QString &session, const QString &config = {});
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
    QString dir, configDir, lastError;
    Preferences prefs;
    QByteArray lastSettings, writtenSettings;
    QJsonArray parked;
    QAction *restoreAction = nullptr;
    QStackedWidget *pages;
    void showSettings();
    void applySettings(const Preferences &next);
    void loadSettings(const QJsonObject &legacy);
    void updateTabWidth(Editor *ed);
    void restoreDrafts();
    Editor *addDeferred(const QJsonObject &item);
    QByteArray lastState;
    QJsonObject strings;
    QSet<QString> cached, opening;
    QFutureWatcher<QString> writer;
    bool writing = false;
    QHash<QString, int> revisions;
    QSet<QString> previousIds, writtenIds;
    QByteArray writtenState;
    bool restoring = false;
    QTimer idle, deadline, titleDelay, findDelay;
    QStringList recent;
    struct ClosedTab {
        QString path, text, encoding, stamp;
        int index, cursor, scroll, zoom;
        bool crlf, modified, pinned;
    };
    QList<ClosedTab> closed;
    QAction *reopenAction = nullptr;
    QMenu *recentMenu = nullptr;
    void remember(const QString &path);
    void fillRecent();
    void setPin(Editor *ed, bool pin);
    void arrangePins();
    void duplicate(Editor *ed);
    void reopen();
    void tabMenu(const QPoint &point);
    void closeGroup(const QList<Editor *> &editors);
    void rememberClosed(Editor *ed, int index);
    int indexOf(Editor *ed) const;
    QString suggestedName(Editor *ed) const;
    void applyTop();
    void updateMatches();
    void searchTabs();
    void resetScope();
    QTextCursor scope;
    QLabel *matchCount;
    QCheckBox *wrapSearch, *selectionOnly;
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
    void removePlaceholder(Editor *ed);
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
