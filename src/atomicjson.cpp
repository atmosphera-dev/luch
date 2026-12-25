#include "atomicjson.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

#include <cerrno>
#include <cstring>

#include <sys/stat.h>
#include <unistd.h>

namespace Luch {

namespace {

QByteArray toBytes(const QJsonObject &document)
{
    return QJsonDocument(document).toJson(QJsonDocument::Indented);
}

QString systemError(int code)
{
    return QString::fromLocal8Bit(std::strerror(code));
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
    if (::fsync(file.handle()) != 0) {
        error = QStringLiteral("%1: %2").arg(path, systemError(errno));
        return false;
    }
    return true;
}

} // namespace

JsonRead readJsonObject(const QString &path)
{
    // lstat, because a dangling link is an entry and not an absent file.
    struct stat entry;
    if (::lstat(QFile::encodeName(path).constData(), &entry) != 0) {
        const int code = errno;
        if (code == ENOENT)
            return {};
        return failedRead(path, systemError(code));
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
        // Unlike a rename, link() refuses to replace an existing name.
        if (::link(QFile::encodeName(temporary).constData(),
                   QFile::encodeName(path).constData()) == 0) {
            outcome = JsonCreate::Created;
        } else {
            const int code = errno;
            if (code == EEXIST)
                outcome = JsonCreate::AlreadyExists;
            else
                error = QStringLiteral("%1: %2").arg(path, systemError(code));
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
