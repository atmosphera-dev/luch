#include "singleinstance.h"

#include "platform.h"
#include "target.h"

#include <QDeadlineTimer>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QStandardPaths>

namespace Luch {

namespace {
// Claiming and leaving take one connection attempt at most, and the lock of a
// process that died is taken over at once.
constexpr int kLockWaitMs = 5000;

QString socketPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
        + QStringLiteral("/luch.sock");
}

// Held while the socket changes hands.
QString lockPath()
{
    return socketPath() + QStringLiteral(".lock");
}

// The socket carries one target per line. A link can hold line breaks of its
// own, which QUrl reads as these codes.
QByteArray socketLine(QString argument)
{
    argument.replace(QLatin1Char('\n'), QLatin1String("%0A"));
    argument.replace(QLatin1Char('\r'), QLatin1String("%0D"));
    return argument.toUtf8() + '\n';
}

// True once every byte has left for the other process. The limit is for the
// whole line, so a process that stopped reading cannot hold this one.
bool sendAll(QLocalSocket &socket, const QByteArray &bytes, int limitMs)
{
    if (socket.write(bytes) != bytes.size())
        return false;
    const QDeadlineTimer limit(limitMs);
    while (socket.bytesToWrite() > 0) {
        if (!socket.waitForBytesWritten(int(limit.remainingTime())))
            return false;
    }
    return true;
}
} // namespace

SingleInstance::SingleInstance(QObject *parent)
    : QObject(parent)
{
}

SingleInstance::~SingleInstance()
{
    if (!m_server)
        return;
    // Closing removes the socket by name. Without the lock that could be the
    // one of the next owner.
    QLockFile lock(lockPath());
    lock.tryLock(kLockWaitMs);
    m_server->close();
}

bool SingleInstance::tryClaim(const Target &target)
{
    const QString argument = target.forwardingArgument();
    switch (Platform::tryClaimSingleInstance(this, argument)) {
    case Platform::InstanceClaim::Claimed:
        return true;
    case Platform::InstanceClaim::Forwarded:
        return false;
    case Platform::InstanceClaim::Unavailable:
        break;
    }

    // No session bus: use a local socket.
    QLocalSocket owner;
    if (claimSocket(owner))
        return true;
    // Without its line break the owner ignores what did arrive, so the link
    // opens once, here.
    if (!sendAll(owner, socketLine(argument), 2000)) {
        owner.abort();
        return true;
    }
    owner.disconnectFromServer();
    return false;
}

// Connects to the owner, or becomes it, in one step for all processes: a socket
// that nobody answers on while we hold the lock was left behind.
bool SingleInstance::claimSocket(QLocalSocket &owner)
{
    QLockFile lock(lockPath());
    const bool locked = lock.tryLock(kLockWaitMs);
    owner.connectToServer(socketPath());
    if (owner.waitForConnected(1000))
        return false;
    if (locked)
        QLocalServer::removeServer(socketPath());
    listenOnSocket(); // if not, run standalone rather than drop the target
    return true;
}

void SingleInstance::listenOnSocket()
{
    m_server = new QLocalServer(this);
    if (!m_server->listen(socketPath())) {
        delete m_server;
        m_server = nullptr;
        return;
    }

    connect(m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_server->nextPendingConnection()) {
            connect(client, &QLocalSocket::readyRead, this, [this, client] {
                while (client->canReadLine()) {
                    const QString line =
                        QString::fromUtf8(client->readLine().chopped(1));
                    if (!line.isEmpty())
                        Q_EMIT targetArrived(line);
                }
            });
            connect(client, &QLocalSocket::disconnected, client,
                    &QLocalSocket::deleteLater);
        }
    });
}

} // namespace Luch
