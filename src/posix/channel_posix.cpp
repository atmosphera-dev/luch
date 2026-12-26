#include "channel.h"

#include <QLocalSocket>

namespace Luch::Platform {

// The socket is a file in a directory that belongs to this user.
void protectChannel(QLocalServer &) {}

bool channelHasOneServer()
{
    return true;
}

Connection connectToOwner(QLocalSocket &socket, const QString &name, int waitMs)
{
    socket.connectToServer(name);
    return socket.waitForConnected(waitMs) ? Connection::Made : Connection::NoServer;
}

ChannelOwner identifyOwner(const QLocalSocket &)
{
    return ChannelOwner::ThisUser;
}

} // namespace Luch::Platform
