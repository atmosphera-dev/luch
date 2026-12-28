#include "traylock.h"

#include "runtimepaths.h"

#include <QDir>
#include <QFileInfo>
#include <QLockFile>

namespace Luch {

QString trayLockPath()
{
    return Platform::lockPath(QStringLiteral("luch-tray"));
}

bool claimTray(QLockFile &lock)
{
    QDir().mkpath(QFileInfo(lock.fileName()).path());
    // The tray can run for weeks, so age says nothing about its lock.
    lock.setStaleLockTime(0);
    return Platform::takeLock(lock, 0) || lock.error() != QLockFile::LockFailedError;
}

} // namespace Luch
