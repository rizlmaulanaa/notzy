#include "storage.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringConverter>
#include <sys/stat.h>

QString canonical(const QString &path) {
    QFileInfo f(path);
    return f.exists() ? f.canonicalFilePath() : f.absoluteFilePath();
}

QString stamp(const QString &path) {
    struct stat s{};
    if (::stat(QFile::encodeName(path).constData(), &s))
        return {};
    return QString("%1:%2:%3:%4:%5:%6:%7")
        .arg(s.st_dev)
        .arg(s.st_ino)
        .arg(s.st_size)
        .arg(s.st_mtim.tv_sec)
        .arg(s.st_mtim.tv_nsec)
        .arg(s.st_ctim.tv_sec)
        .arg(s.st_ctim.tv_nsec);
}

bool atomicWrite(const QString &path, const QByteArray &data, QString &error, const QString *expected) {
    QSaveFile out(path);
    out.setDirectWriteFallback(false);
    if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size()) {
        error = out.errorString();
        return false;
    }
    if (expected && stamp(path) != *expected) {
        error = "File changed during save";
        return false;
    }
    if (!out.commit()) {
        error = out.errorString();
        return false;
    }
    return true;
}

// Windows-1252 differs from Latin-1 only in this range. Undefined bytes
// select the same Latin-1 fallback as the Python reader.
static constexpr QStringView cp1252 = u"€\ufffd‚ƒ„…†‡ˆ‰Š‹Œ\ufffdŽ\ufffd\ufffd‘’“”•–—˜™š›œ\ufffdžŸ";
static_assert(cp1252.size() == 32);

static void decodeLegacy(const QByteArray &data, Document &doc) {
    doc.text = QString::fromLatin1(data);
    doc.encoding = "ANSI";
    for (auto &ch : doc.text) {
        const int i = ch.unicode() - 0x80;
        if (i < 0 || i >= cp1252.size())
            continue;
        if (cp1252[i] == QChar::ReplacementCharacter) {
            doc.text = QString::fromLatin1(data);
            doc.encoding = "Latin-1";
            return;
        }
        ch = cp1252[i];
    }
}

bool readDocument(const QString &path, Document &doc, QString &error) {
    doc.encoding = "UTF-8";
    doc.stamp = stamp(path);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        error = f.errorString();
        return false;
    }
    QByteArray data = f.readAll();
    if (f.error() != QFileDevice::NoError) {
        error = f.errorString();
        return false;
    }
    auto codec = QStringConverter::Utf8;
    if (data.startsWith("\xff\xfe")) {
        codec = QStringConverter::Utf16LE;
        doc.encoding = "UTF-16 LE";
    } else if (data.startsWith("\xfe\xff")) {
        codec = QStringConverter::Utf16BE;
        doc.encoding = "UTF-16 BE";
    } else if (data.startsWith("\xef\xbb\xbf")) {
        doc.encoding = "UTF-8 BOM";
    }
    QStringDecoder decoder(codec, QStringConverter::Flag::Stateless);
    doc.text = decoder.decode(data);
    if (decoder.hasError() && doc.encoding == "UTF-8")
        decodeLegacy(data, doc);
    if ((decoder.hasError() && doc.encoding != "ANSI" && doc.encoding != "Latin-1") ||
        doc.text.contains(QChar::Null)) {
        error = "Unsupported input. Use UTF-8 or UTF-16 with BOM.";
        return false;
    }
    doc.crlf = doc.text.contains("\r\n");
    doc.text.replace("\r\n", "\n").replace('\r', '\n');
    return true;
}

bool encodeDocument(const Document &doc, QByteArray &data, QString &error) {
    QString text = doc.text;
    if (doc.crlf)
        text.replace("\n", "\r\n");
    if (doc.encoding == "UTF-8")
        data = text.toUtf8();
    else if (doc.encoding == "UTF-8 BOM")
        data = QByteArray("\xef\xbb\xbf") + text.toUtf8();
    else if (doc.encoding == "UTF-16 LE" || doc.encoding == "UTF-16 BE") {
        QStringEncoder encoder(doc.encoding == "UTF-16 LE" ? QStringConverter::Utf16LE
                                                           : QStringConverter::Utf16BE,
                               QStringConverter::Flag::WriteBom);
        data = encoder.encode(text);
        if (data.isEmpty())
            data = doc.encoding == "UTF-16 LE" ? "\xff\xfe" : "\xfe\xff";
    } else {
        if (doc.encoding == "ANSI" || doc.encoding == "Latin-1") {
            data.clear();
            data.reserve(text.size());
            for (QChar ch : text) {
                int value = ch.unicode();
                if (doc.encoding == "ANSI" && (value > 255 || (value >= 128 && value < 160))) {
                    const auto i = cp1252.indexOf(ch);
                    value = (i < 0 || ch == QChar::ReplacementCharacter) ? -1 : 128 + i;
                }
                if (value < 0 || value > 255) {
                    error = "Cannot represent this character in " + doc.encoding;
                    return false;
                }
                data.append(char(value));
            }
            return true;
        }
        error = "Unknown encoding";
        return false;
    }
    return true;
}

bool validId(const QString &key) {
    static const QRegularExpression id("\\A[0-9a-f]{32}\\z");
    return id.match(key).hasMatch();
}

QJsonObject readMetadata(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    auto state = QJsonDocument::fromJson(file.readAll()).object();
    if (!state["tabs"].isArray())
        return {};
    QSet<QString> seen;
    for (const auto &item : state["tabs"].toArray()) {
        auto t = item.toObject();
        auto key = t["id"].toString();
        if (!validId(key) || seen.contains(key))
            return {};
        seen.insert(key);
    }
    return state;
}
