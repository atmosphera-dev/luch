#include "platform.h"

#include "appiconprovider_win.h"
#include "transport.h"

#include <QCoreApplication>
#include <QDir>
#include <QIcon>
#include <QQmlEngine>

namespace Luch::Platform {

bool browserLaunchDeactivatesPicker()
{
    return true;
}

void installImageProviders(QQmlEngine &engine)
{
    engine.addImageProvider(QStringLiteral("appicon"), new AppIconProvider);
}

QList<PluginDirectory> installedPluginDirs()
{
    const QString path = QDir(QCoreApplication::applicationDirPath())
                             .filePath(QStringLiteral("luch-plugins"));
    return {{path, path}};
}

QString pluginSuffix()
{
    return QStringLiteral(".dll");
}

QIcon trayIcon()
{
    QIcon icon;
    for (const int size : {32, 48, 64})
        icon.addFile(QStringLiteral(":/Luch/assets/luch-%1.png").arg(size));
    return icon;
}

std::unique_ptr<Transport> createTransport()
{
    return nullptr;
}

} // namespace Luch::Platform
