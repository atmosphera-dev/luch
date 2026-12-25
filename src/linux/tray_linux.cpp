#include "platform.h"

#include <QObject>

namespace Luch::Platform {

bool startMayBecomeTray()
{
    return false;
}

bool oneTrayPerUser()
{
    return false;
}

void addTrayEntries(QMenu *) {}

QString trayQuitText()
{
    return QObject::tr("Quit");
}

} // namespace Luch::Platform
