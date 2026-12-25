#include "platform.h"

#include "backgroundeffect.h"
#include "openrequests.h"
#include "xdgactivation.h"

#include <LayerShellQt/Window>
#include <QDebug>
#include <QIcon>
#include <QProcess>
#include <QQuickWindow>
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

    const QStringList schemes = {QStringLiteral("x-scheme-handler/http"),
                                 QStringLiteral("x-scheme-handler/https")};
    QStringList args = {QStringLiteral("default"),
                        QStringLiteral("luch.desktop")};
    args += schemes;
    const int rc = QProcess::execute(xdgMime, args);
    if (rc != 0) {
        qCritical().noquote()
            << QStringLiteral("luch: xdg-mime default failed (%1)").arg(rc);
        return rc;
    }

    for (const QString &scheme : schemes) {
        QProcess query;
        query.start(xdgMime, {QStringLiteral("query"),
                              QStringLiteral("default"), scheme});
        query.waitForFinished();
        printf("  %s -> %s", qPrintable(scheme),
               qPrintable(QString::fromUtf8(query.readAllStandardOutput()
                                                .trimmed())));
        printf("\n");
    }
    printf("luch is now the default handler for http and https.\n");
    return 0;
}

QString defaultHandlerHelp()
{
    return QStringLiteral("Register luch as the default http/https handler "
                          "via xdg-mime, then exit.");
}

std::unique_ptr<OpenRequests> createOpenRequests(QCoreApplication &)
{
    return std::make_unique<OpenRequests>();
}

void configurePickerWindow(QQuickWindow *window)
{
    auto *layer = LayerShellQt::Window::get(window);
    layer->setLayer(LayerShellQt::Window::LayerOverlay);
    layer->setAnchors({});
    layer->setKeyboardInteractivity(
        LayerShellQt::Window::KeyboardInteractivityExclusive);
    layer->setScope(QStringLiteral("luch-picker"));
}

void showPickerWindow(QQuickWindow *window)
{
    window->show();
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

} // namespace Luch::Platform
