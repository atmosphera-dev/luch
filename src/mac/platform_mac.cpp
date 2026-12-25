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
    QIcon icon(QStringLiteral(":/Luch/assets/luch-32.png"));
    icon.addFile(QStringLiteral(":/Luch/assets/luch-64.png"));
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
