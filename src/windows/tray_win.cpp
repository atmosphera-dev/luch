#include "platform.h"

#include <QMenuBar>
#include <QObject>

namespace Luch::Platform {

bool oneTrayPerUser()
{
    return true;
}

// The entry for the default browser comes with the registration.
void addTrayEntries(QMenu *, const std::function<void(const QString &)> &) {}

std::unique_ptr<QMenuBar> createTrayAppMenu(const std::function<void()> &)
{
    return nullptr;
}

QString trayQuitText()
{
    return QObject::tr("Quit Luch");
}

} // namespace Luch::Platform
