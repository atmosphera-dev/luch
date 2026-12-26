#include "platform.h"

#include <QMenuBar>

namespace Luch::Platform {

bool startMayBecomeTray()
{
    return false;
}

bool oneTrayPerUser()
{
    return false;
}

bool trayClickOpensSettings()
{
    return false;
}

void addTrayEntries(QMenu *, const std::function<void(const QString &)> &) {}

std::unique_ptr<QMenuBar> createTrayAppMenu(const std::function<void()> &)
{
    return nullptr;
}

QString trayQuitText()
{
    return QObject::tr("Quit");
}

} // namespace Luch::Platform
