#include "channel.h"

namespace Luch::Platform {

// The socket is a file in a directory that belongs to this user.
void protectChannel(QLocalServer &) {}

bool channelHasOneServer()
{
    return true;
}

ChannelOwner identifyOwner(const QLocalSocket &)
{
    return ChannelOwner::ThisUser;
}

} // namespace Luch::Platform
