#include "atomicjson.h"

#include "storage.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

namespace Luch {

namespace {

QByteArray toBytes(const QJsonObject &document)
{
    return QJsonDocument(document).toJson(QJsonDocument::Indented);
}

JsonRead failedRead(const QString &path, const QString &reason)
{
    return {JsonRead::Failed, {}, QStringLiteral("%1: %2").arg(path, reason)};
}

bool ensureParentDirectory(const QString &path, QString &error)
{
    const QString directory = QFileInfo(path).absolutePath();
    if (QDir().mkpath(directory))
        return true;
    error = QStringLiteral("cannot create directory %1").arg(directory);
    return false;
}

// Writes a new file and waits until its bytes are on disk.
bool writeNewSyncedFile(const QString &path, const QByteArray &bytes,
                        QString &error)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        error = QStringLiteral("%1: %2").arg(path, file.errorString());
        return false;
    }
    if (file.write(bytes) != bytes.size() || !file.flush()) {
        error = QStringLiteral("%1: %2").arg(path, file.errorString());
        return false;
    }
    QString reason;
    if (!Platform::syncFile(file, reason)) {
        error = QStringLiteral("%1: %2").arg(path, reason);
        return false;
    }
    return true;
}

} // namespace

JsonRead readJsonObject(const QString &path)
{
    QString reason;
    switch (Platform::entryState(path, reason)) {
    case Platform::EntryState::Missing:
        return {};
    case Platform::EntryState::Unknown:
        return failedRead(path, reason);
    case Platform::EntryState::Present:
        break;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return failedRead(path, file.errorString());
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError)
        return failedRead(path, file.errorString());

    QJsonParseError parseError;
    const QJsonDocument json = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return failedRead(path, parseError.errorString());
    if (!json.isObject())
        return failedRead(path, QStringLiteral("not a JSON object"));
    return {JsonRead::Valid, json.object(), {}};
}

bool writeJsonAtomically(const QString &path, const QJsonObject &document,
                         QString &error)
{
    if (!ensureParentDirectory(path, error))
        return false;
    QSaveFile file(path);
    // Writing in place could leave half a file behind.
    file.setDirectWriteFallback(false);
    const QByteArray bytes = toBytes(document);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()
        || !file.commit()) {
        error = QStringLiteral("%1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

JsonCreate createJsonIfAbsent(const QString &path, const QJsonObject &document,
                              QString &error)
{
    if (!ensureParentDirectory(path, error))
        return JsonCreate::Failed;
    const QString temporary = QStringLiteral("%1.%2.tmp").arg(
        path, QUuid::createUuid().toString(QUuid::WithoutBraces));
    JsonCreate outcome = JsonCreate::Failed;
    if (writeNewSyncedFile(temporary, toBytes(document), error)) {
        QString reason;
        switch (Platform::createLink(temporary, path, reason)) {
        case Platform::LinkResult::Created:
            outcome = JsonCreate::Created;
            break;
        case Platform::LinkResult::NameTaken:
            outcome = JsonCreate::AlreadyExists;
            break;
        case Platform::LinkResult::Failed:
            error = QStringLiteral("%1: %2").arg(path, reason);
            break;
        }
    }
    QFile::remove(temporary);
    return outcome;
}

JsonRead readOrCreateJson(const QString &path, const QJsonObject &defaults)
{
    const JsonRead stored = readJsonObject(path);
    if (stored.state != JsonRead::Missing)
        return stored;
    QString error;
    switch (createJsonIfAbsent(path, defaults, error)) {
    case JsonCreate::Created:
        return {JsonRead::Valid, defaults, {}};
    case JsonCreate::AlreadyExists:
        return readJsonObject(path);
    case JsonCreate::Failed:
        break;
    }
    return {JsonRead::Failed, {}, error};
}

} // namespace Luch
