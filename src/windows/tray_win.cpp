#include "defaultbrowserentry.h"
#include "platform.h"
#include "registration_win.h"
#include "setdefault_win.h"

#include <QMenu>
#include <QMenuBar>

namespace Luch::Platform {

namespace {

bool isDefault()
{
    return isDefaultBrowser(registryRoot(), ownProgram(), windowsDefaultApps());
}

void makeDefault(const std::function<void(const QString &note)> &finished)
{
    const DefaultRequest request =
        requestDefault(registryRoot(), ownProgram(), windowsDefaultApps());
    // Once they are open, the settings of Windows speak for themselves.
    finished(request.settingsOpened ? QString() : nextStep(request));
}

} // namespace

bool oneTrayPerUser()
{
    return true;
}

bool trayClickOpensSettings()
{
    return true;
}

void addTrayEntries(QMenu *menu, const std::function<void(const QString &)> &notify)
{
    addDefaultBrowserEntry(menu, isDefault, makeDefault, notify);
    menu->addSeparator();
}

std::unique_ptr<QMenuBar> createTrayAppMenu(const std::function<void()> &)
{
    return nullptr;
}

QString trayQuitText()
{
    return QObject::tr("Quit Luch");
}

} // namespace Luch::Platform
