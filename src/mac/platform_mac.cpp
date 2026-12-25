#include "platform.h"

#include "bundleiconprovider.h"
#include "bundlepaths.h"
#include "transport.h"

#include <QIcon>
#include <QQmlEngine>

namespace Luch::Platform {

bool browserLaunchDeactivatesPicker()
{
    return true;
}

void installImageProviders(QQmlEngine &engine)
{
    engine.addImageProvider(QStringLiteral("appicon"), new BundleIconProvider);
}

QList<PluginDirectory> installedPluginDirs()
{
    const QDir contents = bundleContents();
    return {{contents.filePath(QStringLiteral("Resources/plugins")),
             contents.filePath(QStringLiteral("PlugIns/luch"))}};
}

QIcon trayIcon()
{
    // 18 pt, the menu bar's icon height, at 1x and 2x. As a mask it becomes a
    // template image, which macOS draws in the menu bar's text color.
    QIcon icon(QStringLiteral(":/Luch/assets/luch-tray-18.png"));
    icon.addFile(QStringLiteral(":/Luch/assets/luch-tray-36.png"));
    icon.setIsMask(true);
    return icon;
}

std::unique_ptr<Transport> createTransport()
{
    return nullptr;
}

InstanceClaim tryClaimSingleInstance(SingleInstance *, const QString &)
{
    return InstanceClaim::Unavailable;
}

} // namespace Luch::Platform
