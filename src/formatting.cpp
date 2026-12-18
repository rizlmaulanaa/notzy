#include "window.h"
#include <QFontDatabase>
#include <QSyntaxHighlighter>
#include <QTextBlock>

namespace {
// Formatting is a view of the original text. No rich text enters the undo
// stack, clipboard, session snapshots or files.
class InlinePreview final : public QSyntaxHighlighter {
  public:
    explicit InlinePreview(QTextDocument *doc) : QSyntaxHighlighter(doc) {
        const auto fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        code.setFontFamilies({fixed.family()});
        code.setFontFixedPitch(true);
        code.setBackground(QColor(128, 128, 128, 46));
    }

  private:
    QTextCharFormat code;

    void highlightBlock(const QString &text) override {
        // Parse quoted commands first so shell patterns like '*.txt' are literal.
        const QStringView line(text);
        int open = -1, plain = 0;
        for (int i = line.indexOf('\''); i >= 0; i = line.indexOf('\'', i + 1)) {
            if (i && line[i - 1] == '\\')
                continue;
            const bool leftWord = i && line[i - 1].isLetterOrNumber();
            const bool rightWord = i + 1 < line.size() && line[i + 1].isLetterOrNumber();
            if (open >= 0 && i > open + 1 && !line[i - 1].isSpace() && !rightWord) {
                highlightText(line.sliced(plain, open - plain), plain);
                setFormat(open + 1, i - open - 1, code);
                plain = i + 1;
                open = -1;
            } else if (!leftWord && i + 1 < line.size() && !line[i + 1].isSpace()) {
                open = i;
            }
        }
        highlightText(line.sliced(plain), plain);
    }

    void highlightText(QStringView text, int offset) {
        for (QStringView marker : {u"*", u"_", u"++"}) {
            const int width = marker.size();
            int start = -1;
            for (int i = text.indexOf(marker); i >= 0; i = text.indexOf(marker, i + width)) {
                const int end = i + width;
                // Leave identifiers like some_variable_name and escaped markers alone.
                if ((i && text[i - 1] == '\\') ||
                    (marker == u"_" && i && end < text.size() && text[i - 1].isLetterOrNumber() &&
                     text[end].isLetterOrNumber()))
                    continue;
                if (start >= 0 && i > start && !text[i - 1].isSpace()) {
                    style(offset + start, offset + i, marker);
                    start = -1;
                } else if (end < text.size() && !text[end].isSpace()) {
                    start = end;
                }
            }
        }
    }

    void style(int start, int end, QStringView marker) {
        // Keep the other styles when a span contains e.g. *_two styles_*.
        while (start < end) {
            auto fmt = format(start);
            int next = start + 1;
            while (next < end && format(next) == fmt)
                ++next;
            if (marker == u"*")
                fmt.setFontWeight(QFont::Bold);
            else if (marker == u"_")
                fmt.setFontItalic(true);
            else
                fmt.setFontUnderline(true);
            setFormat(start, next - start, fmt);
            start = next;
        }
    }
};
} // namespace

void Editor::checkFormatting(QStringView text) {
    if (formatting && !preview &&
        (text.contains('*') || text.contains('_') || text.contains('+') || text.contains('\'')))
        preview = new InlinePreview(document());
}

void Editor::setFormatting(bool enabled) {
    if (formatting == enabled)
        return;
    formatting = enabled;
    if (!enabled) {
        delete preview;
        preview = nullptr;
    } else {
        for (auto block = document()->begin(); block.isValid() && !preview; block = block.next())
            checkFormatting(block.text());
    }
}

void Editor::toggleFormat(const QString &marker) {
    if (!formatting || isReadOnly() || marker.isEmpty())
        return;
    auto c = textCursor();
    const int width = marker.size();
    int first = c.selectionStart(), last = c.selectionEnd();
    const bool selected = c.hasSelection();
    auto around = c;
    auto matches = [&](int pos) {
        if (pos < 0 || pos + width >= document()->characterCount())
            return false;
        around.setPosition(pos);
        around.setPosition(pos + width, QTextCursor::KeepAnchor);
        return around.selectedText() == marker;
    };
    if (matches(first - width) && matches(last)) {
        // Toggle off a pair surrounding the selected text or an empty pair.
        const auto content = c.selectedText();
        first -= width;
        c.setPosition(first);
        c.setPosition(last + width, QTextCursor::KeepAnchor);
        c.insertText(content);
        last = c.position();
    } else if (!selected) {
        if (matches(last) && !c.atBlockStart() && !document()->characterAt(first - 1).isSpace()) {
            // Finish typing inside a pair without adding another pair.
            c.setPosition(last + width);
            setTextCursor(c);
            return;
        }
        c.beginEditBlock();
        c.insertText(marker + marker);
        c.endEditBlock();
        first += width;
        last = first;
    } else {
        auto lines = c.selectedText().split(QChar::ParagraphSeparator);
        for (auto &line : lines) {
            auto body = QStringView(line).trimmed();
            if (body.isEmpty())
                continue;
            const int offset = body.data() - line.constData();
            const int length = body.size();
            if (length >= 2 * width && body.startsWith(marker) && body.endsWith(marker) &&
                body.indexOf(marker, width) == length - width) {
                line.remove(offset + length - width, width);
                line.remove(offset, width);
            } else {
                line.insert(offset + length, marker);
                line.insert(offset, marker);
            }
        }
        auto replacement = lines.join(QChar::ParagraphSeparator);
        if (replacement == c.selectedText())
            return;
        c.insertText(replacement);
        last = c.position();
    }
    c.setPosition(first);
    c.setPosition(last, QTextCursor::KeepAnchor);
    setTextCursor(c);
}
