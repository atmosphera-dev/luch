#include "channel.h"

#include "useridentity_win.h"

#include <QLocalServer>
#include <QLocalSocket>

#include <qt_windows.h>

namespace Luch::Platform {

void protectChannel(QLocalServer &server)
{
    server.setSocketOptions(QLocalServer::UserAccessOption);
}

// Every process that may open the pipe can add a server to its name.
bool channelHasOneServer()
{
    return false;
}

ChannelOwner identifyOwner(const QLocalSocket &connection)
{
    // Another user could have taken the name first, to collect links. The process alone
    // proves nothing: it only made the pipe, and its number can belong to another one by
    // now. It has to be ours too, so that a Luch without the rights of an administrator
    // does not pass links to one that has them.
    const auto pipe = reinterpret_cast<HANDLE>(connection.socketDescriptor());
    ULONG process = 0;
    if (GetNamedPipeServerProcessId(pipe, &process)) {
        const QString user = userOfProcess(process);
        if (!user.isEmpty() && user == ownUser() && ownerOfPipe(pipe) == user) {
            // The user's click gave this process the right to come to the front.
            // It is the owner that shows the link.
            AllowSetForegroundWindow(process);
            return ChannelOwner::ThisUser;
        }
    }
    // An owner that has just exited cannot be asked either.
    return PeekNamedPipe(pipe, nullptr, 0, nullptr, nullptr, nullptr)
        ? ChannelOwner::SomebodyElse
        : ChannelOwner::Gone;
}

} // namespace Luch::Platform
