#include "window.h"
#include <QtWidgets>

Preferences Preferences::fromJson(const QJsonObject &data) {
    Preferences p;
    if (data["theme"] == "light" || data["theme"] == "dark")
        p.theme = data["theme"].toString();
    if (data["language"] == "id")
        p.language = "id";
    QFont font;
    if (data["font"].isString() && font.fromString(data["font"].toString()) && font.pointSizeF() > 0)
        p.editorFont = font;
    p.translucent = data["translucent"].toBool(p.translucent);
    p.showStatus = data["statusbar"].toBool(p.showStatus);
    p.onTop = data["onTop"].toBool(p.onTop);
    p.formatting = data["formatting"].toBool(p.formatting);
    p.wrap = data["wrap"].toBool(p.wrap);
    p.autoTitles = data["autoTitles"].toBool(p.autoTitles);
    p.rememberRecent = data["rememberRecent"].toBool(p.rememberRecent);
    p.restoreSession = data["restoreSession"].toBool(p.restoreSession);
    p.rememberSize = data["rememberSize"].toBool(p.rememberSize);
    p.opacity = qBound(10, data["opacity"].toInt(p.opacity), 100);
    p.titleWords = qBound(1, data["titleWords"].toInt(p.titleWords), 10);
    p.titleLength = qBound(4, data["titleLength"].toInt(p.titleLength), 80);
    p.tabWidth = qBound(1, data["tabWidth"].toInt(p.tabWidth), 16);
    p.padding = qBound(0, data["padding"].toInt(p.padding), 80);
    p.autosave = qBound(250, data["autosave"].toInt(p.autosave), 5000);
    p.width = qBound(400, data["width"].toInt(p.width), 8192);
    p.height = qBound(280, data["height"].toInt(p.height), 8192);
    return p;
}

QByteArray Preferences::serialize(const QByteArray &geometry) const {
    QJsonObject data{{"version", 1},
                     {"theme", theme},
                     {"language", language},
                     {"font", editorFont.toString()},
                     {"wrap", wrap},
                     {"formatting", formatting},
                     {"translucent", translucent},
                     {"opacity", opacity},
                     {"statusbar", showStatus},
                     {"onTop", onTop},
                     {"autoTitles", autoTitles},
                     {"titleWords", titleWords},
                     {"titleLength", titleLength},
                     {"rememberRecent", rememberRecent},
                     {"tabWidth", tabWidth},
                     {"padding", padding},
                     {"autosave", autosave},
                     {"restoreSession", restoreSession},
                     {"rememberSize", rememberSize},
                     {"width", width},
                     {"height", height}};
    if (!geometry.isEmpty())
        data["geometry"] = QString::fromLatin1(geometry.toBase64());
    return QJsonDocument(data).toJson();
}

void Window::loadSettings(const QJsonObject &legacy) {
    auto state = legacy;
    for (auto name : {"/settings.json", "/settings.json.bak"}) {
        QFile file(configDir + name);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        auto data = QJsonDocument::fromJson(file.readAll()).object();
        if (data["version"] == 1) {
            state = data;
            break;
        }
    }
    prefs = Preferences::fromJson(state);
    idle.setInterval(prefs.autosave);
    resize(QSize(prefs.width, prefs.height).boundedTo(screen()->availableGeometry().size()));
    if (!prefs.rememberSize)
        return;
    const auto geometry = QByteArray::fromBase64(state["geometry"].toString().toLatin1());
    if (!restoreGeometry(geometry) && !geometry.isEmpty()) {
        // Qt can reject a saved geometry after a screen or scaling change.
        // Recover the normal client size, without forcing the old position.
        QDataStream stream(geometry);
        quint32 magic;
        quint16 major, minor;
        QRect frame, normal;
        stream >> magic >> major >> minor >> frame >> normal;
        if (stream.status() == QDataStream::Ok && magic == 0x01d9d0cb && major <= 3 && normal.isValid())
            resize(normal.size().boundedTo(screen()->availableGeometry().size()));
    }
}

void Window::applySettings(const Preferences &next) {
    const bool changeFont = prefs.editorFont != next.editorFont;
    const bool changeTop = prefs.onTop != next.onTop;
    prefs = next;
    if (!prefs.rememberRecent)
        recent.clear();
    idle.setInterval(prefs.autosave);
    for (int i = 0; i < tabs->count(); ++i) {
        auto ed = at(i);
        if (changeFont) {
            ed->setFont(prefs.editorFont);
            ed->zoom = 0;
            if (!ed->deferred.isEmpty())
                ed->deferred["zoom"] = 0;
        }
        ed->setFormatting(prefs.formatting);
        updateTabWidth(ed);
        ed->setLineWrapMode(prefs.wrap ? Editor::WidgetWidth : Editor::NoWrap);
        ed->headingChanged = true;
        if (!prefs.autoTitles) {
            ed->heading.clear();
            ed->deferred.remove("title");
        }
    }
    styleWindow();
    if (changeTop)
        applyTop();
    statusBar()->setVisible(prefs.showStatus);
    buildMenus();
    refresh();
    updateStatus();
    if (!store())
        QMessageBox::warning(this, "Notzy", t("session_error", lastError));
}

// Construct the form on demand. Widgets hold edits until Apply, including a reset.
void Window::showSettings() {
    if (pages->currentIndex() != 0)
        return;
    auto page = new QWidget;
    page->setObjectName("settingsPage");
    page->setAutoFillBackground(true);
    auto layout = new QVBoxLayout(page);
    layout->setContentsMargins(14, 8, 14, 10);
    auto header = new QHBoxLayout;
    auto back = new QToolButton;
    back->setArrowType(Qt::LeftArrow);
    back->setAutoRaise(true);
    back->setToolTip(t("cancel") + " (Esc)");
    back->setAccessibleName(t("cancel"));
    header->addWidget(back);
    auto heading = new QLabel(t("settings"));
    auto titleFont = heading->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 3);
    heading->setFont(titleFont);
    header->addWidget(heading, 1);
    layout->addLayout(header);
    auto scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto body = new QWidget;
    auto content = new QVBoxLayout(body);
    content->setSpacing(12);
    content->setContentsMargins(6, 6, 10, 6);
    scroll->setWidget(body);
    layout->addWidget(scroll, 1);

    QFormLayout *form = nullptr;
    auto section = [&](const QString &key) {
        auto box = new QGroupBox(t(key).remove("…"));
        content->addWidget(box);
        form = new QFormLayout(box);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        form->setLabelAlignment(Qt::AlignLeft);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setVerticalSpacing(8);
    };
    auto check = [&](const QString &key) {
        auto field = new QCheckBox(t(key));
        field->setObjectName(key);
        form->addRow(field);
        return field;
    };
    auto number = [&](const QString &key, int min, int max, const QString &unit = {}) {
        auto field = new QSpinBox;
        field->setObjectName(key);
        field->setRange(min, max);
        field->setSuffix(unit);
        field->setMaximumWidth(160);
        form->addRow(t(key).remove("…"), field);
        return field;
    };
    section("appearance");
    auto theme = new QComboBox;
    theme->setObjectName("theme");
    for (QString key : {"system", "light", "dark"})
        theme->addItem(t(key), key);
    form->addRow(t("theme"), theme);
    auto language = new QComboBox;
    language->setObjectName("language");
    language->addItem("English", "en");
    language->addItem("Bahasa Indonesia", "id");
    form->addRow(t("language"), language);
    auto translucent = check("translucent");
    auto opacity = number("opacity", 10, 100, "%");
    connect(translucent, &QCheckBox::toggled, opacity, &QWidget::setEnabled);
    auto onTop = check("top");

    section("font");
    auto family = new QFontComboBox;
    family->setObjectName("fontFamily");
    family->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    family->setMinimumContentsLength(12);
    form->addRow(t("font_family"), family);
    auto size = number("font_size", 1, 256, " pt");
    auto preview = new QLabel(t("preview"));
    preview->setObjectName("fontPreview");
    preview->setWordWrap(true);
    preview->setMargin(6);
    preview->setMaximumHeight(160);
    preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    form->addRow(preview);
    // A substituted family in the font picker must not overwrite a saved font
    // (or reset tab zoom) when only unrelated preferences change.
    auto chosenFont = [=] {
        auto font = family->property("originalFont").value<QFont>();
        if (family->currentIndex() != family->property("originalIndex").toInt())
            font.setFamily(family->currentFont().family());
        if (size->value() != font.pointSize())
            font.setPointSize(size->value());
        return font;
    };
    auto updatePreview = [=] { preview->setFont(chosenFont()); };
    connect(family, &QFontComboBox::currentFontChanged, preview, updatePreview);
    connect(size, &QSpinBox::valueChanged, preview, updatePreview);

    section("editor");
    auto wrap = check("wrap");
    auto formatting = check("formatting");
    auto formatHint = new QLabel(t("format_hint"));
    formatHint->setWordWrap(true);
    form->addRow(formatHint);
    auto status = check("statusbar");
    auto titles = check("auto_titles");
    auto words = number("title_words", 1, 10);
    auto length = number("title_length", 4, 80);
    connect(titles, &QCheckBox::toggled, words, &QWidget::setEnabled);
    connect(titles, &QCheckBox::toggled, length, &QWidget::setEnabled);
    auto tabWidth = number("tab_width", 1, 16);
    auto padding = number("padding", 0, 80, " px");
    auto autosave = number("autosave", 250, 5000, " ms");
    autosave->setSingleStep(50);

    section("startup");
    auto restore = check("restore_session");
    auto hint = new QLabel(t("restore_hint"));
    hint->setWordWrap(true);
    form->addRow(hint);
    auto rememberSize = check("remember_size");
    auto width = number("width", 400, 8192, " px");
    auto height = number("height", 280, 8192, " px");
    connect(rememberSize, &QCheckBox::toggled, width, &QWidget::setDisabled);
    connect(rememberSize, &QCheckBox::toggled, height, &QWidget::setDisabled);

    section("privacy");
    auto remember = check("remember");
    auto clear = new QPushButton(t("clear_recent"));
    clear->setObjectName("clearHistory");
    clear->setCheckable(true);
    clear->setEnabled(!recent.isEmpty());
    form->addRow(clear);
    auto cleared = new QLabel(t("clear_hint"));
    cleared->setWordWrap(true);
    form->addRow(cleared);
    auto updateHint = [=] { cleared->setVisible(clear->isChecked() || !remember->isChecked()); };
    connect(clear, &QPushButton::toggled, cleared, updateHint);
    connect(remember, &QCheckBox::toggled, cleared, updateHint);

    section("about");
    form->addRow(new QLabel("Notzy " + QCoreApplication::applicationVersion() + " · Qt " + qVersion() +
                            " · MIT"));
    auto shortcuts = new QToolButton;
    shortcuts->setText(t("shortcuts"));
    shortcuts->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    shortcuts->setCheckable(true);
    shortcuts->setArrowType(Qt::RightArrow);
    form->addRow(shortcuts);
    auto keys = new QWidget;
    auto list = new QFormLayout(keys);
    for (auto action : menuBar()->actions()) {
        if (!action->menu())
            continue;
        for (auto entry : action->menu()->actions()) {
            QStringList sequences;
            for (auto key : entry->shortcuts())
                sequences << key.toString(QKeySequence::NativeText);
            if (!sequences.isEmpty())
                list->addRow(entry->text().remove('&'), new QLabel(sequences.join(" / ")));
        }
    }
    list->addRow(t("switch_tabs"), new QLabel("Ctrl+Tab / Ctrl+Shift+Tab"));
    list->addRow(t("number_tabs"), new QLabel("Ctrl+1–8 / Ctrl+9"));
    form->addRow(keys);
    keys->hide();
    connect(shortcuts, &QToolButton::toggled, keys, [=](bool show) {
        shortcuts->setArrowType(show ? Qt::DownArrow : Qt::RightArrow);
        keys->setVisible(show);
    });
    content->addStretch();

    auto footer = new QHBoxLayout;
    auto reset = new QPushButton(t("reset"));
    reset->setObjectName("resetSettings");
    auto cancel = new QPushButton(t("cancel"));
    cancel->setObjectName("cancelSettings");
    auto apply = new QPushButton(t("apply"));
    apply->setObjectName("applySettings");
    apply->setDefault(true);
    footer->addWidget(reset);
    footer->addStretch();
    footer->addWidget(cancel);
    footer->addWidget(apply);
    layout->addLayout(footer);

    auto populate = [=](const Preferences &p) {
        theme->setCurrentIndex(theme->findData(p.theme));
        language->setCurrentIndex(language->findData(p.language));
        translucent->setChecked(p.translucent);
        opacity->setEnabled(p.translucent);
        opacity->setValue(p.opacity);
        onTop->setChecked(p.onTop);
        const QSignalBlocker blocker(family);
        family->setCurrentFont(p.editorFont);
        family->setProperty("originalFont", p.editorFont);
        family->setProperty("originalIndex", family->currentIndex());
        size->setValue(p.editorFont.pointSize());
        updatePreview();
        wrap->setChecked(p.wrap);
        formatting->setChecked(p.formatting);
        status->setChecked(p.showStatus);
        titles->setChecked(p.autoTitles);
        words->setEnabled(p.autoTitles);
        length->setEnabled(p.autoTitles);
        words->setValue(p.titleWords);
        length->setValue(p.titleLength);
        tabWidth->setValue(p.tabWidth);
        padding->setValue(p.padding);
        autosave->setValue(p.autosave);
        restore->setChecked(p.restoreSession);
        rememberSize->setChecked(p.rememberSize);
        width->setValue(p.width);
        height->setValue(p.height);
        remember->setChecked(p.rememberRecent);
        clear->setChecked(false);
        updateHint();
    };
    populate(prefs);
    connect(reset, &QPushButton::clicked, page, [=] { populate(Preferences{}); });
    auto leave = [this, page] {
        pages->setCurrentIndex(0);
        pages->removeWidget(page);
        page->deleteLater();
        menuBar()->setEnabled(true);
        menuBar()->show();
        statusBar()->setVisible(prefs.showStatus);
        current()->setFocus();
    };
    connect(back, &QToolButton::clicked, page, leave);
    connect(cancel, &QPushButton::clicked, page, leave);
    connect(new QShortcut(QKeySequence(Qt::Key_Escape), page), &QShortcut::activated, page, leave);
    connect(new QShortcut(QKeySequence("Ctrl+Q"), page), &QShortcut::activated, this, &Window::close);
    connect(apply, &QPushButton::clicked, page, [=] {
        Preferences next;
        next.theme = theme->currentData().toString();
        next.language = language->currentData().toString();
        next.translucent = translucent->isChecked();
        next.opacity = opacity->value();
        next.onTop = onTop->isChecked();
        next.editorFont = chosenFont();
        next.wrap = wrap->isChecked();
        next.formatting = formatting->isChecked();
        next.showStatus = status->isChecked();
        next.autoTitles = titles->isChecked();
        next.titleWords = words->value();
        next.titleLength = length->value();
        next.tabWidth = tabWidth->value();
        next.padding = padding->value();
        next.autosave = autosave->value();
        next.restoreSession = restore->isChecked();
        next.rememberSize = rememberSize->isChecked();
        next.width = width->value();
        next.height = height->value();
        next.rememberRecent = remember->isChecked();
        if (clear->isChecked())
            recent.clear();
        leave();
        applySettings(next);
    });
    pages->addWidget(page);
    pages->setCurrentWidget(page);
    menuBar()->setEnabled(false);
    menuBar()->hide();
    statusBar()->hide();
    back->setFocus();
}
