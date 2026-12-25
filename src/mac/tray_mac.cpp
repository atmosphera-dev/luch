#include "platform.h"

#include <QObject>

namespace Luch::Platform {

bool oneTrayPerUser()
{
    return true;
}

QString trayQuitText()
{
    return QObject::tr("Quit Luch");
}

} // namespace Luch::Platform
