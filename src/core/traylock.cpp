#include "traylock.h"

#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QStandardPaths>

namespace Luch {

QString trayLockPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
        + QStringLiteral("/luch-tray.lock");
}

bool claimTray(QLockFile &lock)
{
    QDir().mkpath(QFileInfo(lock.fileName()).path());
    // The tray can run for weeks, so age says nothing about its lock.
    lock.setStaleLockTime(0);
    return lock.tryLock(0) || lock.error() != QLockFile::LockFailedError;
}

} // namespace Luch
