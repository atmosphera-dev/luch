#include "singleinstance.h"

#include "channel.h"
#include "platform.h"
#include "runtimepaths.h"
#include "target.h"

#include <QDeadlineTimer>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>

#include <utility>

namespace Luch {

namespace {
// Claiming and leaving take one connection attempt at most, and the lock of a
// process that died is taken over at once.
constexpr int kLockWaitMs = 5000;

// Held while the socket changes hands.
QString channelLock()
{
    return Platform::lockPath(QStringLiteral("luch.sock"));
}

// The socket carries one target per line. A link can hold line breaks of its
// own, which QUrl reads as these codes.
QByteArray socketLine(QString argument)
{
    argument.replace(QLatin1Char('\n'), QLatin1String("%0A"));
    argument.replace(QLatin1Char('\r'), QLatin1String("%0D"));
    return argument.toUtf8() + '\n';
}

// What the owner sends back for each line, once the link has a place there.
const QByteArray kReceived = QByteArrayLiteral("received\n");

// Whether to become the owner after connecting to one has failed.
bool channelIsFree(bool locked, QLocalSocket::LocalSocketError failure)
{
    if (Platform::channelHasOneServer())
        return true; // otherwise listening fails
    // A server that has no room for another connection is still the owner.
    return locked && failure == QLocalSocket::ServerNotFoundError;
}

enum class Handoff {
    Received,
    Closed,    // the owner went away and did not take the link
    Unanswered // the owner is there but does not react
};

// The limit is for the whole exchange, so a hung owner cannot hold this process.
Handoff handOver(QLocalSocket &owner, const QByteArray &line, int limitMs)
{
    const QDeadlineTimer limit(limitMs);
    owner.write(line);
    while (!owner.canReadLine()) {
        const int left = int(limit.remainingTime());
        const bool progress = owner.bytesToWrite() > 0 ? owner.waitForBytesWritten(left)
                                                       : owner.waitForReadyRead(left);
        // The answer can arrive together with the end of the connection.
        if (!progress && !owner.canReadLine())
            return owner.state() == QLocalSocket::UnconnectedState ? Handoff::Closed
                                                                   : Handoff::Unanswered;
    }
    return owner.readLine() == kReceived ? Handoff::Received : Handoff::Unanswered;
}
} // namespace

SingleInstance::SingleInstance(QObject *parent)
    : QObject(parent)
{
}

SingleInstance::~SingleInstance()
{
    leave();
}

void SingleInstance::leave()
{
    if (!m_server)
        return;
    // Closing removes the socket by name. Without the lock that could be the
    // one of the next owner.
    QLockFile lock(channelLock());
    Platform::takeLock(lock, kLockWaitMs);
    m_server->close();
    // Closes the connections too, which tells their senders.
    delete std::exchange(m_server, nullptr);
}

bool SingleInstance::tryClaim(const Target &target, int answerLimitMs)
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
    for (;;) {
        QLocalSocket owner;
        if (claimSocket(owner))
            return true;
        switch (Platform::identifyOwner(owner)) {
        case Platform::ChannelOwner::ThisUser:
            break;
        case Platform::ChannelOwner::SomebodyElse:
            return true; // it does not get to see the link
        case Platform::ChannelOwner::Gone:
            continue;
        }
        switch (handOver(owner, socketLine(argument), answerLimitMs)) {
        case Handoff::Received:
            return false;
        case Handoff::Closed:
            continue; // its place is free, or already has the next owner
        case Handoff::Unanswered:
            // Without its line break the owner ignores what did arrive.
            owner.abort();
            return true;
        }
    }
}

// Connects to the owner, or becomes it, in one step for all processes: a socket
// that nobody answers on while we hold the lock was left behind.
bool SingleInstance::claimSocket(QLocalSocket &owner)
{
    QLockFile lock(channelLock());
    const bool locked = Platform::takeLock(lock, kLockWaitMs);
    owner.connectToServer(Platform::channelName());
    if (owner.waitForConnected(1000))
        return false;
    if (locked)
        QLocalServer::removeServer(Platform::channelName());
    // If it does not listen, run standalone rather than drop the target.
    if (channelIsFree(locked, owner.error()))
        listenOnSocket();
    return true;
}

void SingleInstance::listenOnSocket()
{
    m_server = new QLocalServer(this);
    Platform::protectChannel(*m_server);
    if (!m_server->listen(Platform::channelName())) {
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
                    client->write(kReceived);
                }
                client->flush();
            });
            connect(client, &QLocalSocket::disconnected, client,
                    &QLocalSocket::deleteLater);
        }
    });
}

} // namespace Luch
