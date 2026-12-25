#include "platform.h"
#include "singleinstance.h"
#include "target.h"
#include "test-config-home.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QSemaphore>
#include <QtTest>

#include <thread>

using namespace Luch;

// No native route, so the local socket is used on every platform.
Platform::InstanceClaim Platform::tryClaimSingleInstance(SingleInstance *,
                                                         const QString &)
{
    return InstanceClaim::Unavailable;
}

namespace {

// Far more than a socket holds while nobody reads.
Target longLink()
{
    Target target;
    target.raw = target.urlForm =
        QStringLiteral("https://example.test/") + QString(8 * 1024 * 1024, QLatin1Char('x'));
    return target;
}

} // namespace

// What a second Luch reports about the link it hands to the first one.
class SocketHandoffTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_home{QDir::tempPath() + QStringLiteral("/sh-XXXXXX")};
    QString m_socket;

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(!testConfigHome(m_home).isEmpty());
        qputenv("XDG_RUNTIME_DIR", QFile::encodeName(m_home.path()));
        const QString directory =
            QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        QVERIFY(directory.startsWith(m_home.path()));
        QVERIFY(QDir().mkpath(directory));
        m_socket = directory + QStringLiteral("/luch.sock");
    }

    void aLinkThatWasNotSentStaysHere()
    {
        QLocalServer hung; // accepts connections and never reads
        QVERIFY2(hung.listen(m_socket), qPrintable(hung.errorString()));
        QVERIFY(SingleInstance().tryClaim(longLink()));
        // The other one may recover, so its socket is not taken away.
        QVERIFY(hung.isListening());
        QVERIFY(QFile::exists(m_socket));
    }

    void aLongLinkArrivesWhole()
    {
        const Target link = longLink();
        QByteArray received;
        QSemaphore listening;
        std::thread owner([&] {
            QLocalServer server;
            const bool ready = server.listen(m_socket);
            listening.release();
            if (!ready || !server.waitForNewConnection(30000))
                return;
            QLocalSocket *const client = server.nextPendingConnection();
            while (!received.endsWith('\n') && client->waitForReadyRead(30000))
                received += client->readAll();
        });
        listening.acquire();
        const bool keptHere = SingleInstance().tryClaim(link);
        owner.join();
        QVERIFY(!keptHere);
        QVERIFY(received == link.raw.toUtf8() + '\n');
    }
};

QTEST_GUILESS_MAIN(SocketHandoffTest)
#include "socket-handoff.moc"
