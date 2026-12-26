#include "channel.h"

#include "useridentity_win.h"

#include <QDeadlineTimer>
#include <QLocalServer>
#include <QLocalSocket>

#include <qt_windows.h>

#include <string>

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

Connection connectToOwner(QLocalSocket &socket, const QString &name, int waitMs)
{
    // Not with connectToServer(): that lets a server with the privilege for it, for
    // example a system service, act as this user.
    const std::wstring path = QStringLiteral("\\\\.\\pipe\\%1").arg(name).toStdWString();
    const QDeadlineTimer limit(waitMs);
    for (;;) {
        const HANDLE pipe = CreateFileW(
            path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) {
            socket.setSocketDescriptor(reinterpret_cast<qintptr>(pipe));
            return Connection::Made;
        }
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND)
            return Connection::NoServer;
        // Waiting without a limit would be 0, which stands for the server's own.
        if (error != ERROR_PIPE_BUSY || limit.hasExpired()
            || !WaitNamedPipeW(path.c_str(), DWORD(qMax(qint64(1), limit.remainingTime()))))
            return Connection::Refused;
    }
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
        if (!user.isEmpty())
            return ChannelOwner::SomebodyElse;
    }
    // An owner that has just exited cannot be asked either.
    return PeekNamedPipe(pipe, nullptr, 0, nullptr, nullptr, nullptr)
        ? ChannelOwner::SomebodyElse
        : ChannelOwner::Gone;
}

} // namespace Luch::Platform
