#include "openrequests.h"
#include "platform.h"

namespace Luch::Platform {

void preAppInit() {}

// A start without arguments shows the help for now, and a second tray only says
// that one is running.
bool startMayBecomeTray()
{
    return false;
}

std::unique_ptr<OpenRequests> createOpenRequests(QCoreApplication &)
{
    return std::make_unique<OpenRequests>();
}

} // namespace Luch::Platform
