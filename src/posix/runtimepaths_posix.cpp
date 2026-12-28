#include "runtimepaths.h"

#include <QLockFile>
#include <QStandardPaths>

namespace Luch::Platform {

namespace {

QString runtimePath(const QString &name)
{
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
        + QLatin1Char('/') + name;
}

} // namespace

QString channelName()
{
    return channelBase() + QStringLiteral(".sock");
}

QString channelBase()
{
    return runtimePath(QStringLiteral("luch"));
}

QString lockPath(const QString &name)
{
    return runtimePath(name) + QStringLiteral(".lock");
}

bool takeLock(QLockFile &lock, int waitMs)
{
    return lock.tryLock(waitMs);
}

} // namespace Luch::Platform
