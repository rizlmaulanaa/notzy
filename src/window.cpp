#include "window.h"
#include "ui_data.h"
#include <QtWidgets>
#include <cmath>

Editor::Editor(const QString &text, const QFont &font, bool wrap)
    : key(QUuid::createUuid().toString(QUuid::Id128)) {
    setFrameShape(NoFrame);
    setTabStopDistance(4 * fontMetrics().horizontalAdvance(' '));
    setFont(font);
    setLineWrapMode(wrap ? WidgetWidth : NoWrap);
    setPlainText(text);
    for (int i = 0; i < text.size(); ++i)
        if (text[i].isHighSurrogate())
            pairs.append(i);
    connect(document(), &QTextDocument::contentsChange, this, &Editor::track);
}

bool Editor::dirty() const {
    if (!deferred.isEmpty())
        return deferred["modified"].toBool();
    return document()->isModified() && (!path.isEmpty() || !document()->isEmpty());
}

// Qt cursor offsets use UTF-16. Track only supplementary characters.
void Editor::track(int start, int removed, int added) {
    pending = true;
    auto first = std::lower_bound(pairs.begin(), pairs.end(), start);
    auto last = std::lower_bound(first, pairs.end(), start + removed);
    auto tail = pairs.erase(first, last);
    int index = tail - pairs.begin();
    if (added != removed)
        for (; tail != pairs.end(); ++tail)
            *tail += added - removed;
    if (!added || start >= document()->characterCount() - 1)
        return;
    QTextCursor c(document());
    c.setPosition(start);
    c.setPosition(qMin(start + added, document()->characterCount() - 1), QTextCursor::KeepAnchor);
    auto inserted = c.selectedText();
    for (int i = 0; i < inserted.size(); ++i)
        if (inserted[i].isHighSurrogate())
            pairs.insert(index++, start + i);
}

int Editor::characters(int start, int end) const {
    auto a = std::lower_bound(pairs.begin(), pairs.end(), start);
    return end - start - (std::lower_bound(a, pairs.end(), end) - a);
}

QString Window::t(const QString &key, const QString &a, const QString &b) const {
    return strings[language].toObject()[key].toString(key).replace("{1}", b).replace("{0}", a);
}

static QIcon icon(const QString &name, const QString &fallback = {}) {
    return QIcon::fromTheme(name, fallback.isEmpty() ? QIcon() : QIcon::fromTheme(fallback));
}

static QToolButton *button(const QString &name, const QString &fallback = {}) {
    auto b = new QToolButton;
    b->setAutoRaise(true);
    b->setIcon(icon(name, fallback));
    return b;
}

Window::Window(const QString &session) : dir(session) {
    strings = QJsonDocument::fromJson(labels).object();
    resize(900, 620);
    setWindowIcon(icon("notzy", "accessories-text-editor"));
    tabs = new QTabBar;
    tabs->setDocumentMode(true);
    tabs->setTabsClosable(true);
    tabs->setMovable(true);
    tabs->setExpanding(false);
    tabs->setElideMode(Qt::ElideRight);
    tabs->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    connect(tabs, &QTabBar::tabCloseRequested, this, &Window::closeTab);
    connect(tabs, &QTabBar::currentChanged, this, &Window::activate);
    plus = button("list-add", "tab-new");
    connect(plus, &QToolButton::clicked, this, [this] { newTab(); });
    auto row = new QWidget;
    row->setObjectName("tabrow");
    row->setAttribute(Qt::WA_StyledBackground);
    auto tl = new QHBoxLayout(row);
    tl->setContentsMargins(4, 0, 4, 0);
    tl->setSpacing(2);
    tl->addWidget(tabs);
    tl->addWidget(plus);
    tl->addStretch();
    quick = new QHBoxLayout;
    quick->setSpacing(0);
    tl->addLayout(quick);
    stack = new QStackedWidget;
    buildFind();
    auto central = new QWidget;
    central->setObjectName("central");
    auto layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(row);
    stackBox = new QWidget;
    auto sb = new QVBoxLayout(stackBox);
    sb->setContentsMargins(0, 0, 0, 0);
    sb->addWidget(stack);
    layout->addWidget(stackBox);
    shadow = new QWidget(stackBox);
    shadow->setObjectName("shadow");
    shadow->setFixedHeight(6);
    shadow->setAttribute(Qt::WA_StyledBackground);
    shadow->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(findBar);
    setCentralWidget(central);

    pos = new QLabel;
    chars = new QLabel;
    zoom = new QLabel;
    eol = new QLabel;
    encoding = new QLabel;
    for (auto label : {pos, chars}) {
        label->setContentsMargins(8, 0, 8, 0);
        statusBar()->addWidget(label);
    }
    for (auto label : {zoom, eol, encoding}) {
        label->setContentsMargins(12, 0, 12, 0);
        statusBar()->addPermanentWidget(label);
    }
    idle.setInterval(800);
    deadline.setInterval(5000);
    for (auto timer : {&idle, &deadline}) {
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, this, &Window::autoStore);
    }
    connect(&writer, &QFutureWatcher<QString>::finished, this, [this] {
        if (writing && writer.isFinished())
            finishWrite();
    });
    setAcceptDrops(true);
    restoring = true;
    load();
    restoring = false;
    buildMenus();
    styleWindow();
    statusBar()->setVisible(showStatus);
    if (!tabs->count())
        newTab();
    for (int step : {-1, 1}) {
        auto key = new QShortcut(QKeySequence(step == 1 ? "Ctrl+Tab" : "Ctrl+Shift+Tab"), this);
        connect(key, &QShortcut::activated, this, [this, step] {
            int n = tabs->count();
            if (n)
                tabs->setCurrentIndex((tabs->currentIndex() + step + n) % n);
        });
    }
}

void Window::resizeEvent(QResizeEvent *e) {
    QMainWindow::resizeEvent(e);
    shadow->setGeometry(0, 0, stackBox->width(), 6);
    shadow->raise();
}

void Window::styleWindow() {
    setAttribute(Qt::WA_TranslucentBackground, translucent);
    setStyleSheet(
        (translucent ? QString(glass).arg(int(std::nearbyint(opacity * 255.0 / 100))) : QString()) +
        separators);
}

Editor *Window::at(int i) const { return static_cast<Editor *>(tabs->tabData(i).value<QObject *>()); }

Editor *Window::current() const { return at(tabs->currentIndex()); }

Editor *Window::newTab(const QString &text, const QString &path, bool select) {
    auto ed = new Editor(text, editorFont, wrap);
    ed->path = path;
    ed->viewport()->installEventFilter(this);
    connect(ed, &QPlainTextEdit::textChanged, this, [this] {
        updateStatus();
        idle.start();
        if (!deadline.isActive())
            deadline.start();
    });
    connect(ed, &QPlainTextEdit::cursorPositionChanged, this, &Window::updateStatus);
    connect(ed, &QPlainTextEdit::modificationChanged, this, &Window::refresh);
    stack->addWidget(ed);
    QSignalBlocker blocker(tabs);
    int index = tabs->addTab(title(ed));
    tabs->setTabData(index, QVariant::fromValue<QObject *>(ed));
    if (select || tabs->count() == 1)
        tabs->setCurrentIndex(index);
    blocker.unblock();
    if (!restoring)
        activate();
    return ed;
}

QString Window::title(Editor *ed) const {
    return ed->path.isEmpty() ? t("untitled") : QFileInfo(ed->path).fileName();
}

void Window::refresh() {
    for (int i = 0; i < tabs->count(); ++i) {
        auto ed = at(i);
        QString name = title(ed) + (ed->dirty() ? " •" : "");
        tabs->setTabText(i, name);
        tabs->setTabToolTip(i, ed->path.isEmpty() ? title(ed) : ed->path);
        if (ed == current())
            setWindowTitle(name + " — Notzy");
    }
}

void Window::activate() {
    if (auto ed = current()) {
        materialize(ed);
        stack->setCurrentWidget(ed);
        refresh();
        updateStatus();
        ed->setFocus();
        idle.start();
    }
}

void Window::updateStatus() {
    auto ed = current();
    if (!ed)
        return;
    auto c = ed->textCursor();
    pos->setText(
        t("ln_col", QString::number(c.blockNumber() + 1), QString::number(c.positionInBlock() + 1)));
    auto n = QString::number(ed->characters(0, ed->document()->characterCount() - 1));
    auto selected = ed->characters(c.selectionStart(), c.selectionEnd());
    chars->setText(selected ? t("sel_chars", QString::number(selected), n) : t("chars", n));
    auto base = qMax(1., editorFont.pointSizeF());
    zoom->setText(QString::number(qRound((base + ed->zoom) / base * 100)) + "%");
    eol->setText(ed->crlf ? "Windows (CRLF)" : "Unix (LF)");
    encoding->setText(ed->encoding);
}

void Window::changeZoom(int delta) {
    auto ed = current();
    if (!ed->deferred.isEmpty())
        return;
    if (!delta)
        delta = -ed->zoom;
    if (ed->zoom + delta < -8 || ed->zoom + delta > 40)
        return;
    ed->zoomIn(delta);
    ed->zoom += delta;
    updateStatus();
    idle.start();
}

bool Window::eventFilter(QObject *obj, QEvent *evt) {
    if (evt->type() == QEvent::Wheel) {
        auto wheel = static_cast<QWheelEvent *>(evt);
        if (wheel->modifiers() & Qt::ControlModifier) {
            changeZoom(wheel->angleDelta().y() > 0 ? 1 : -1);
            return true;
        }
    }
    return QMainWindow::eventFilter(obj, evt);
}

void Window::dragEnterEvent(QDragEnterEvent *e) {
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void Window::dropEvent(QDropEvent *e) {
    for (auto url : e->mimeData()->urls())
        if (url.isLocalFile())
            requestOpen(url.toLocalFile());
}
