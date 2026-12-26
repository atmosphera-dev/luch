#include "platform.h"

namespace Luch::Platform {

// Windows has no session bus. SingleInstance then uses its local socket, a pipe.
InstanceClaim tryClaimSingleInstance(SingleInstance *, const QString &)
{
    return InstanceClaim::Unavailable;
}

} // namespace Luch::Platform
