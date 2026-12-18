#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QString>

struct Document {
    QString text;
    QString encoding = "UTF-8";
    bool crlf = false;
    QString stamp;
};

QString stamp(const QString &path);
QString canonical(const QString &path);
bool readDocument(const QString &path, Document &doc, QString &error);
bool encodeDocument(const Document &doc, QByteArray &data, QString &error);
bool atomicWrite(const QString &path, const QByteArray &data, QString &error,
                 const QString *expected = nullptr);
QJsonObject readMetadata(const QString &path);
bool validId(const QString &key);
