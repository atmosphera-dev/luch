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
    // Links from a normal program must not reach a picker with the rights of an
    // administrator, which would start programs that have them too.
    return channelBase() + (isElevated() ? QStringLiteral("-admin") : QString());
}

QString channelBase()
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
    QDeadlineTimer deletion(500);
    const QDeadlineTimer limit(waitMs);
    // Links that are opened together start one process each, and are shown in the
    // order in which these get the lock. tryLock() would sleep longer after each
    // try, while a process that starts later finds the lock free.
    while (!lock.tryLock(0)) {
        if (lock.error() == QLockFile::LockFailedError) {
            if (limit.hasExpired())
                return false;
            deletion.setRemainingTime(500);
        } else if (lock.error() != QLockFile::PermissionError || deletion.hasExpired()) {
            return false;
        }
        QThread::msleep(5);
    }
    return true;
}

} // namespace Luch::Platform
