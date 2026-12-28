#include "traymenu.h"

#include "platform.h"
#include "settings.h"
#include "settingtoggle.h"

#include <QCoreApplication>
#include <QMenu>
#include <QSystemTrayIcon>

namespace Luch {

void fillTrayMenu(QMenu *menu, Settings *settings,
                  const std::function<void(const QString &)> &notify)
{
    // Before the entries show them: another process may have changed them.
    QObject::connect(menu, &QMenu::aboutToShow, settings, &Settings::reload);
    bindSettingToggle(
        menu->addAction(QObject::tr("Always show bottom panel")), settings,
        &Settings::showDissection, &Settings::setShowDissection,
        &Settings::showDissectionChanged);
    bindSettingToggle(
        menu->addAction(QObject::tr("Log payload")), settings,
        &Settings::logPayload, &Settings::setLogPayload,
        &Settings::logPayloadChanged);

    menu->addSeparator();
    Platform::addTrayEntries(menu, notify);
    QObject::connect(menu->addAction(Platform::trayQuitText()), &QAction::triggered,
                     qApp, &QCoreApplication::quit);
}

void openOnClick(QSystemTrayIcon &tray, const std::function<void()> &open)
{
    QObject::connect(&tray, &QSystemTrayIcon::activated, &tray,
                     [open](QSystemTrayIcon::ActivationReason reason) {
                         if (reason == QSystemTrayIcon::Trigger)
                             open();
                     });
}

} // namespace Luch
