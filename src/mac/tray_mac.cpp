#include "defaultbrowserentry_mac.h"
#include "platform.h"
#include "setdefault_mac.h"

#include <QMenu>

namespace Luch::Platform {

bool oneTrayPerUser()
{
    return true;
}

void addTrayEntries(QMenu *menu)
{
    addDefaultBrowserEntry(menu, isDefaultBrowser, requestDefaultBrowser);
    menu->addSeparator();
}

QString trayQuitText()
{
    return QObject::tr("Quit Luch");
}

} // namespace Luch::Platform
