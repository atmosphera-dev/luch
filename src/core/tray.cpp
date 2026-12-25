#include "tray.h"

#include "platform.h"
#include "settings.h"
#include "settingtoggle.h"
#include "traymenu.h"

#include <QApplication>
#include <QIcon>
#include <QMenu>
#include <QSystemTrayIcon>

namespace Luch {

int runTray()
{
    Settings settings;
    // Store a missing file or a pending migration. On failure the tray stays
    // up, so a repaired file can be changed without a restart.
    settings.save();

    QSystemTrayIcon tray(Platform::trayIcon());
    tray.setToolTip(QStringLiteral("luch — link router settings"));

    QMenu menu;
    fillTrayMenu(&menu, &settings);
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
    return QApplication::exec();
}

} // namespace Luch
