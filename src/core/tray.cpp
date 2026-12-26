#include "tray.h"

#include "openrequests.h"
#include "platform.h"
#include "settings.h"
#include "settingswindow.h"
#include "settingtoggle.h"
#include "traylock.h"
#include "traymenu.h"

#include <QApplication>
#include <QIcon>
#include <QLockFile>
#include <QMenuBar>
#include <QSystemTrayIcon>

#include <cstdio>

namespace Luch {

namespace {

// In place of a tray that does not react. Ends when the window is closed.
int showSettingsHere()
{
    Settings settings;
    SettingsWindow window(settings);
    return window.show() ? QApplication::exec() : 1;
}

} // namespace

int runTray(OpenRequests &requests, TrayStart start)
{
    QLockFile lock(trayLockPath());
    bool tookOver = false;
    if (Platform::oneTrayPerUser() && !claimTray(lock)) {
        const RunningTray running = start == TrayStart::AppOpened
            ? requests.openRunningTray([&lock] { return claimTray(lock); })
            : RunningTray::Opened;
        switch (running) {
        case RunningTray::Opened:
            printf("Luch is already running.\n");
            return 0;
        case RunningTray::Unanswered:
            printf("Luch is already running, but does not answer.\n");
            std::fflush(stdout);
            return showSettingsHere();
        case RunningTray::Ended:
            tookOver = true;
            break;
        }
    }

    Settings settings;
    // Store a missing file or a pending migration. On failure the tray stays
    // up, so a repaired file can be changed without a restart.
    settings.save();

    QSystemTrayIcon tray(Platform::trayIcon());
    tray.setToolTip(QStringLiteral("luch — link router settings"));

    QMenu menu;
    fillTrayMenu(&menu, &settings, [&tray](const QString &text) {
        tray.showMessage(QStringLiteral("Luch"), text);
    });
    tray.setContextMenu(&menu);
    tray.show();
    // After show(): a hidden icon drops its messages.
    bindSettingsError(
        &settings, &tray, tray.toolTip(),
        [&tray](const QString &text) { tray.setToolTip(text); },
        [&tray](const QString &error) {
            tray.showMessage(QObject::tr("Luch settings"), error,
                             QSystemTrayIcon::Warning);
        });

    SettingsWindow settingsWindow(settings);
    QObject::connect(&requests, &OpenRequests::openedAgain, &tray,
                     [&settingsWindow] { settingsWindow.show(); });
    if (Platform::trayClickOpensSettings())
        openOnClick(tray, [&settingsWindow] { settingsWindow.show(); });
    const auto appMenu = Platform::createTrayAppMenu([&settingsWindow] { settingsWindow.close(); });
    // Closing the settings leaves the tray running.
    QApplication::setQuitOnLastWindowClosed(false);
    requests.trayStarted();
    // The user started Luch a second time, and would wonder about a mere icon.
    if (tookOver)
        settingsWindow.show();
    return QApplication::exec();
}

} // namespace Luch
