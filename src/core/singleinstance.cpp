#include "singleinstance.h"

#include "platform.h"
#include "target.h"

#include <QDeadlineTimer>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStandardPaths>

namespace Luch {

namespace {
const QString kSocketName = QStringLiteral("luch.sock");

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
    if (m_server)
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

    // No session bus owner claim — fall back to a local socket.
    if (registerSocket())
        return true;

    // Socket path busy: forward over the socket to the listening owner.
    const QString path =
        QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
        + QStringLiteral("/") + kSocketName;
    QLocalSocket socket;
    socket.connectToServer(path);
    if (socket.waitForConnected(1000)) {
        // Without its line break the owner ignores what did arrive, so the
        // link opens once, here.
        if (!sendAll(socket, socketLine(argument), 2000)) {
            socket.abort();
            return true;
        }
        socket.disconnectFromServer();
        return false;
    }

    // Stale socket file with nobody listening: clean it and claim.
    QLocalServer::removeServer(path);
    if (registerSocket())
        return true;

    // Nothing worked; run standalone rather than drop the target.
    return true;
}

bool SingleInstance::registerSocket()
{
    const QString path =
        QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
        + QStringLiteral("/") + kSocketName;

    m_server = new QLocalServer(this);
    if (!m_server->listen(path)) {
        delete m_server;
        m_server = nullptr;
        return false;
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
    return true;
}

} // namespace Luch
