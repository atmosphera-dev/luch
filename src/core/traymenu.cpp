#include "traymenu.h"

#include "platform.h"
#include "settings.h"
#include "settingtoggle.h"

#include <QCoreApplication>
#include <QMenu>

namespace Luch {

void fillTrayMenu(QMenu *menu, Settings *settings)
{
    bindSettingToggle(
        menu->addAction(QObject::tr("Always show bottom panel")), settings,
        &Settings::showDissection, &Settings::setShowDissection,
        &Settings::showDissectionChanged);
    bindSettingToggle(
        menu->addAction(QObject::tr("Log payload")), settings,
        &Settings::logPayload, &Settings::setLogPayload,
        &Settings::logPayloadChanged);

    menu->addSeparator();
    Platform::addTrayEntries(menu);
    QObject::connect(menu->addAction(Platform::trayQuitText()), &QAction::triggered,
                     qApp, &QCoreApplication::quit);
}

} // namespace Luch
