#include "platform.h"

#include "backdrop.h"
#include "bundleiconprovider.h"
#include "bundlepaths.h"
#include "transport.h"

#include <QDebug>
#include <QIcon>
#include <QQmlEngine>

namespace Luch::Platform {

namespace {

class NoBackdrop final : public Backdrop
{
public:
    bool blurAvailable() const override { return false; }
    void setWindow(QWindow *) override {}
    void setBlurRects(const QVariantList &) override {}
};

} // namespace

void preAppInit() {}

int setDefaultHandler()
{
    qCritical("luch: default-handler registration is unavailable");
    return 1;
}

void configurePickerWindow(QQuickWindow *) {}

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
    return {};
}

std::unique_ptr<Backdrop> createBackdrop()
{
    return std::make_unique<NoBackdrop>();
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
