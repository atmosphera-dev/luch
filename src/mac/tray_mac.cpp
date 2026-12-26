#include "defaultbrowserentry.h"
#include "platform.h"
#include "setdefault_mac.h"

#include <QMenuBar>

namespace Luch::Platform {

bool oneTrayPerUser()
{
    return true;
}

bool trayClickOpensSettings()
{
    return false;
}

void addTrayEntries(QMenu *menu, const std::function<void(const QString &)> &notify)
{
    addDefaultBrowserEntry(menu, isDefaultBrowser, requestDefaultBrowser, notify);
    menu->addSeparator();
}

std::unique_ptr<QMenuBar> createTrayAppMenu(const std::function<void()> &closeWindow)
{
    // Without a parent it belongs to the whole app. The role puts the entry in
    // the place of Qt's own Quit, which would end the tray.
    auto menuBar = std::make_unique<QMenuBar>(nullptr);
    QAction *const close =
        menuBar->addMenu(QObject::tr("Luch"))->addAction(QObject::tr("Close Settings"));
    close->setMenuRole(QAction::QuitRole);
    close->setShortcut(Qt::CTRL | Qt::Key_Q); // Cmd+Q
    QObject::connect(close, &QAction::triggered, menuBar.get(), closeWindow);
    return menuBar;
}

QString trayQuitText()
{
    return QObject::tr("Quit Luch");
}

} // namespace Luch::Platform
