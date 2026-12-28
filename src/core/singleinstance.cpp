#include "singleinstance.h"

#include "channel.h"
#include "lineexchange.h"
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

// Whether to become the owner after connecting to one has failed.
bool channelIsFree(bool locked, Platform::Connection connection)
{
    if (Platform::channelHasOneServer())
        return true; // otherwise listening fails
    // A server that has no room for another connection is still the owner.
    return locked && connection == Platform::Connection::NoServer;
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

    // No session bus: use a local socket. Owners that go away one after the other must
    // not keep the link from the user.
    const QDeadlineTimer limit(answerLimitMs);
    while (!limit.hasExpired()) {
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
    return true;
}

// Connects to the owner, or becomes it, in one step for all processes: a socket
// that nobody answers on while we hold the lock was left behind.
bool SingleInstance::claimSocket(QLocalSocket &owner)
{
    QLockFile lock(channelLock());
    const bool locked = Platform::takeLock(lock, kLockWaitMs);
    const auto connection = Platform::connectToOwner(owner, Platform::channelName(), 1000);
    if (connection == Platform::Connection::Made)
        return false;
    if (locked)
        QLocalServer::removeServer(Platform::channelName());
    // If it does not listen, run standalone rather than drop the target.
    if (channelIsFree(locked, connection))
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

    answerLines(*m_server, [this](const QString &line) {
        if (!line.isEmpty())
            Q_EMIT targetArrived(line);
    });
}

} // namespace Luch
