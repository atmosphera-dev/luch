#include "platform.h"

#include "backgroundeffect.h"
#include "openrequests.h"
#include "setdefault_linux.h"
#include "transport_linux.h"
#include "xdgactivation.h"

#include <QDebug>
#include <QDir>
#include <QIcon>
#include <QProcess>
#include <QStandardPaths>

namespace Luch::Platform {

int setDefaultHandler()
{
    const QString xdgMime =
        QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
    if (xdgMime.isEmpty()) {
        qCritical().noquote() << QStringLiteral("luch: xdg-mime not found");
        return 1;
    }

    // xdg-mime cannot save the change if this directory is missing.
    const QString configDir = QStandardPaths::writableLocation(
        QStandardPaths::GenericConfigLocation);
    if (!QDir().mkpath(configDir)) {
        qCritical().noquote()
            << QStringLiteral("luch: cannot create %1").arg(configDir);
        return 1;
    }

    const QString self = QStringLiteral("luch.desktop");
    const QStringList schemes = {QStringLiteral("x-scheme-handler/http"),
                                 QStringLiteral("x-scheme-handler/https")};
    const int rc = QProcess::execute(
        xdgMime, QStringList{QStringLiteral("default"), self} + schemes);

    QStringList handlers;
    for (const QString &scheme : schemes) {
        QProcess query;
        query.start(xdgMime, {QStringLiteral("query"),
                              QStringLiteral("default"), scheme});
        query.waitForFinished();
        handlers += QString::fromUtf8(query.readAllStandardOutput().trimmed());
        printf("  %s -> %s\n", qPrintable(scheme),
               handlers.last().isEmpty() ? "none" : qPrintable(handlers.last()));
    }
    if (!isDefaultHandler(self, handlers)) {
        if (rc != 0)
            qCritical().noquote()
                << QStringLiteral("luch: xdg-mime default failed (%1)").arg(rc);
        qCritical("luch: Luch is not the default for both http and https");
        return 1;
    }
    printf("luch is now the default handler for http and https.\n");
    return 0;
}

QString defaultHandlerHelp()
{
    return QStringLiteral("Register luch as the default http/https handler "
                          "via xdg-mime, then exit.");
}

std::optional<CommandLineAction> unregisterAction()
{
    return std::nullopt;
}

std::unique_ptr<OpenRequests> createOpenRequests(QCoreApplication &)
{
    return std::make_unique<OpenRequests>();
}

bool browserLaunchDeactivatesPicker()
{
    return false;
}

void installImageProviders(QQmlEngine &) {}

QList<PluginDirectory> installedPluginDirs()
{
    const QString path = QStringLiteral(LUCH_INSTALLED_PLUGINS_DIR);
    return {{path, path}};
}

QString pluginSuffix()
{
    return QStringLiteral(".so");
}

QIcon trayIcon()
{
    return QIcon::fromTheme(QStringLiteral("luch"));
}

std::unique_ptr<Backdrop> createBackdrop()
{
    return std::make_unique<BackgroundEffect>();
}

std::unique_ptr<FocusTokenRequester> createFocusTokenRequester()
{
    return std::make_unique<XdgActivationTokenRequester>();
}

std::unique_ptr<Transport> createTransport()
{
    return std::make_unique<LinuxTransport>();
}

} // namespace Luch::Platform
