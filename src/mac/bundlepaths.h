#pragma once

#include <QCoreApplication>
#include <QDir>

namespace Luch::Platform {

inline QDir bundleContents()
{
    return QDir(QDir::cleanPath(QCoreApplication::applicationDirPath()
                                + QStringLiteral("/..")));
}

} // namespace Luch::Platform
