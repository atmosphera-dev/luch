#include "platform.h"

#include "backdrop.h"
#include "bundlepaths.h"
#include "focustoken.h"
#include "launcherbackend.h"
#include "transport.h"

#include <QDebug>
#include <QIcon>

namespace Luch::Platform {

namespace {

class NoBackdrop final : public Backdrop
{
public:
    bool blurAvailable() const override { return false; }
    void setWindow(QWindow *) override {}
    void setBlurRects(const QVariantList &) override {}
};

class UnavailableLauncher final : public LauncherBackend
{
public:
    void open(const LaunchCommand &, Done done) override
    {
        done(false, QStringLiteral("Browser launching is unavailable"));
    }
    void persistClipboard(const QString &) override {}
};

} // namespace

void preAppInit() {}

int setDefaultHandler()
{
    qCritical("luch: default-handler registration is unavailable");
    return 1;
}

void configurePickerWindow(QQuickWindow *) {}

QList<PluginDirectory> installedPluginDirs()
{
    const QDir contents = bundleContents();
    return {{contents.filePath(QStringLiteral("Resources/plugins")),
             contents.filePath(QStringLiteral("PlugIns/luch"))}};
}

QList<BrowserEntry> scanBrowsers(const QStringList &)
{
    return {};
}

QIcon trayIcon()
{
    return {};
}

std::unique_ptr<Backdrop> createBackdrop()
{
    return std::make_unique<NoBackdrop>();
}

std::unique_ptr<FocusTokenRequester> createFocusTokenRequester()
{
    return nullptr;
}

std::unique_ptr<LauncherBackend> createLauncherBackend()
{
    return std::make_unique<UnavailableLauncher>();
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
