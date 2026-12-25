#include "platform.h"

namespace Luch::Platform {

// macOS has no session bus. SingleInstance then uses its local socket.
InstanceClaim tryClaimSingleInstance(SingleInstance *, const QString &)
{
    return InstanceClaim::Unavailable;
}

} // namespace Luch::Platform
