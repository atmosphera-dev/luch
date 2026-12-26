#include "listsdir.h"

#include <QCoreApplication>
#include <QDir>

namespace Luch::Platform {

QString installedListsDir()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("lists"));
}

} // namespace Luch::Platform
