#pragma once

#include <QStringList>
#include <functional>
#include <memory>
#include <optional>

#include "config.h"
#include "desktopwatch.h"

class QCoreApplication;
class QIcon;
class QMenu;
class QMenuBar;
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

// First in main, unless the system started Luch for a link: output reaches the
// terminal that Luch was started from.
void attachConsole();
// The link the system started Luch with, if that is all the command line is for.
// Nothing in it is an option, whatever it looks like.
std::optional<QString> systemLink();
// Where each link from the system starts a process: before such a process looks for
// the picker, it waits until the earlier ones have left the order. Every process has
// to leave it, once its link has a place or if it has none.
void awaitEarlierLinks();
void leaveLinkOrder();
void preAppInit();
int setDefaultHandler();
QString defaultHandlerHelp();
// For --unregister, which then ends Luch. Only where nothing else takes the
// registration back.
struct CommandLineAction {
    QString help;
    int (*run)();
};
std::optional<CommandLineAction> unregisterAction();
std::unique_ptr<OpenRequests> createOpenRequests(QCoreApplication &app);
void configurePickerWindow(QQuickWindow *window);
void showPickerWindow(QQuickWindow *window);
// Before the picker comes back from behind a browser that it opened, which may
// have kept the right to be in front for itself.
void reclaimFront();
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
// Of a plugin's library, with the dot.
QString pluginSuffix();
QList<BrowserEntry> scanBrowsers(const QStringList &mimeMatches);
QIcon trayIcon();
// Between the switches and Quit. notify tells the user something.
void addTrayEntries(QMenu *menu, const std::function<void(const QString &)> &notify);
QString trayQuitText();
bool oneTrayPerUser();
// Elsewhere a click on the icon opens the menu.
bool trayClickOpensSettings();
// The app menu of the tray while its settings window is active; null where
// there is none. Its Quit key only closes the window.
std::unique_ptr<QMenuBar> createTrayAppMenu(const std::function<void()> &closeWindow);
// Whether this start can turn out to be one of the app itself, which becomes the
// tray and needs a QApplication from the beginning. Only the running app can tell
// why macOS started it.
bool startMayBecomeTray();
void activateSettingsWindow(QQuickWindow *window);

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
