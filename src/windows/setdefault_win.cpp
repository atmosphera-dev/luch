#include "platform.h"

#include <QDebug>

namespace Luch::Platform {

// Luch does not register itself on Windows yet.
int setDefaultHandler()
{
    qCritical("luch: --set-default does not work on Windows yet");
    return 1;
}

QString defaultHandlerHelp()
{
    return QStringLiteral("Not available on Windows yet.");
}

} // namespace Luch::Platform
