#include "lineexchange.h"

#include <QByteArray>
#include <QDeadlineTimer>
#include <QLocalServer>
#include <QLocalSocket>

namespace Luch {

namespace {
// What the owner sends back for each line, once it has a place there.
const QByteArray kReceived = QByteArrayLiteral("received\n");
} // namespace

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

void answerLines(QLocalServer &server, const std::function<void(const QString &line)> &take)
{
    QObject::connect(&server, &QLocalServer::newConnection, &server, [&server, take] {
        while (QLocalSocket *client = server.nextPendingConnection()) {
            QObject::connect(client, &QLocalSocket::readyRead, &server, [client, take] {
                while (client->canReadLine()) {
                    take(QString::fromUtf8(client->readLine().chopped(1)));
                    client->write(kReceived);
                }
                client->flush();
            });
            QObject::connect(client, &QLocalSocket::disconnected, client,
                             &QLocalSocket::deleteLater);
        }
    });
}

} // namespace Luch
