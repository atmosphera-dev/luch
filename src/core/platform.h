#pragma once

#include <QStringList>
#include <functional>
#include <memory>

#include "config.h"
#include "desktopwatch.h"

class QCoreApplication;
class QIcon;
class QQmlEngine;
class QQuickWindow;

namespace Luch {

class Backdrop;
class FocusTokenRequester;
class LauncherBackend;
class OpenRequests;
class SingleInstance;
class Transport;

namespace Platform {

void preAppInit();
int setDefaultHandler();
QString defaultHandlerHelp();
std::unique_ptr<OpenRequests> createOpenRequests(QCoreApplication &app);
void configurePickerWindow(QQuickWindow *window);
void showPickerWindow(QQuickWindow *window);
// Null where other apps cannot be watched; a picker that loses the focus then
// takes it as the user's doing.
std::unique_ptr<DesktopWatch> watchDesktop(std::function<void(DesktopEvent)> report);
bool browserLaunchDeactivatesPicker();
void installImageProviders(QQmlEngine &engine);

struct PluginDirectory {
    QString manifests;
    QString libraries;
};
QList<PluginDirectory> installedPluginDirs();
QList<BrowserEntry> scanBrowsers(const QStringList &mimeMatches);
QIcon trayIcon();

std::unique_ptr<Backdrop> createBackdrop();
std::unique_ptr<FocusTokenRequester> createFocusTokenRequester();
std::unique_ptr<LauncherBackend> createLauncherBackend();
// May be null when the platform's launcher handles running apps itself.
std::unique_ptr<Transport> createTransport();

enum class InstanceClaim { Claimed, Forwarded, Unavailable };
InstanceClaim tryClaimSingleInstance(SingleInstance *owner,
                                      const QString &target);

} // namespace Platform
} // namespace Luch
