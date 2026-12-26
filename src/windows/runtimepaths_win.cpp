#include "runtimepaths.h"

#include "useridentity_win.h"

#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QStandardPaths>
#include <QThread>

namespace Luch::Platform {

namespace {

QString runDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/luch/run");
}

// A user can be logged in more than once, and each session has its own picker.
QString userAndSession()
{
    return QStringLiteral("%1-%2").arg(ownUser()).arg(ownSession());
}

} // namespace

QString channelName()
{
    // All users share the names of pipes. The directory is part of the name, so
    // processes that share the pipe also share its lock.
    const QByteArray directory = QCryptographicHash::hash(
        runDirectory().toCaseFolded().toUtf8(), QCryptographicHash::Sha256);
    return QStringLiteral("luch-%1-%2")
        .arg(userAndSession(), QString::fromLatin1(directory.toHex().first(16)));
}

QString lockPath(const QString &name)
{
    return QStringLiteral("%1/%2-%3.lock").arg(runDirectory(), name, userAndSession());
}

bool takeLock(QLockFile &lock, int waitMs)
{
    QDir().mkpath(QFileInfo(lock.fileName()).path());
    // While its last owner deletes the file, Windows denies the access to it.
    // Only for a moment, so an access that stays denied has another reason. That
    // moment is not part of the wait for an owner.
    const QDeadlineTimer deletion(500);
    const QDeadlineTimer limit(waitMs);
    for (;;) {
        if (lock.tryLock(int(limit.remainingTime())))
            return true;
        if (lock.error() != QLockFile::PermissionError || deletion.hasExpired())
            return false;
        QThread::msleep(5);
    }
}

} // namespace Luch::Platform
