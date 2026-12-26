#include "platform.h"
#include "singleinstance.h"
#include "target.h"
#include "test-config-home.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QSemaphore>
#include <QtTest>

#include <atomic>
#include <thread>
#include <utility>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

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

Target link(const QString &url = QStringLiteral("https://example.test/"))
{
    Target target;
    target.raw = target.urlForm = url;
    return target;
}

const QByteArray kAnswer = QByteArrayLiteral("received\n");

// An owner that takes one link and answers as told. Returns what it read.
QByteArray serveOne(QLocalServer &server, const QByteArray &answer)
{
    QByteArray received;
    if (!server.waitForNewConnection(30000))
        return received;
    QLocalSocket *const client = server.nextPendingConnection();
    while (!received.endsWith('\n') && client->waitForReadyRead(30000))
        received += client->readAll();
    client->write(answer);
    client->waitForBytesWritten();
    return received;
}

// Another process that holds the lock. QLockFile reads the lock file to see
// whether its owner is alive, so a pipe in its place shows who wants the lock
// and holds them there.
class HeldLock
{
public:
    explicit HeldLock(const QString &path)
        : m_path(QFile::encodeName(path))
        , m_held(mkfifo(m_path.constData(), 0600) == 0)
    {
    }

    ~HeldLock() { release(); }

    bool isHeld() const { return m_held; }

    // True once somebody has tried the lock, and tried it again after that.
    bool waitForWaiter()
    {
        return QTest::qWaitFor([this] { return tried(); }, 30000)
            && QTest::qWaitFor([this] { return !tried(); }, 30000)
            && QTest::qWaitFor([this] { return tried(); }, 30000);
    }

    void release()
    {
        if (std::exchange(m_held, false))
            unlink(m_path.constData());
        letGo();
    }

private:
    void letGo()
    {
        if (m_pipe >= 0)
            close(std::exchange(m_pipe, -1));
    }

    // Opening succeeds only while somebody reads.
    bool tried()
    {
        letGo();
        m_pipe = open(m_path.constData(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
        return m_pipe >= 0;
    }

    QByteArray m_path;
    bool m_held;
    int m_pipe = -1;
};

} // namespace

// What a second Luch reports about the link it hands to the first one.
class SocketHandoffTest : public QObject
{
    Q_OBJECT

    // No longer name: a socket path has room for 103 characters on macOS, and the
    // default temporary directory there takes 48.
    QTemporaryDir m_home{QDir::tempPath() + QStringLiteral("/XXXXXX")};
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
        QVERIFY(SingleInstance().tryClaim(longLink(), 1000));
        // The other one may recover, so its socket is not taken away.
        QVERIFY(hung.isListening());
        QVERIFY(QFile::exists(m_socket));
    }

    // Another process holds the lock until it listens: that one is the owner,
    // whatever its socket looked like before.
    void aClaimWaitsForTheOneInProgress()
    {
        QFile leftover(m_socket); // nobody answers here
        QVERIFY(leftover.open(QIODevice::WriteOnly));
        leftover.close();
        HeldLock other(m_socket + QStringLiteral(".lock"));
        QVERIFY(other.isHeld());
        bool keptHere = true;
        std::thread second([&] { keptHere = SingleInstance().tryClaim(link()); });
        const bool waiting = other.waitForWaiter();
        const bool untouched = QFile::exists(m_socket);
        QLocalServer owner;
        QFile::remove(m_socket);
        const bool listening = owner.listen(m_socket);
        other.release();
        serveOne(owner, kAnswer);
        second.join();
        QVERIFY(waiting);
        QVERIFY(untouched);
        QVERIFY2(listening, qPrintable(owner.errorString()));
        QVERIFY(!keptHere);
    }

    // Closing removes the socket by name, which must not hit a new owner's.
    void anOwnerLeavesUnderTheLock()
    {
        QSemaphore claimed, leave;
        bool keptHere = false;
        std::thread owner([&] {
            SingleInstance single;
            keptHere = single.tryClaim(link());
            claimed.release();
            leave.acquire();
        });
        claimed.acquire();
        HeldLock other(m_socket + QStringLiteral(".lock"));
        const bool locked = other.isHeld();
        leave.release();
        const bool waiting = other.waitForWaiter();
        const bool kept = QFile::exists(m_socket);
        other.release();
        owner.join();
        QVERIFY(keptHere);
        QVERIFY(locked);
        QVERIFY(waiting);
        QVERIFY(kept);
        QVERIFY(!QFile::exists(m_socket));
    }

    void aLongLinkArrivesWhole()
    {
        const Target target = longLink();
        QByteArray received;
        QSemaphore listening;
        std::thread owner([&] {
            QLocalServer server;
            const bool ready = server.listen(m_socket);
            listening.release();
            if (ready)
                received = serveOne(server, kAnswer);
        });
        listening.acquire();
        const bool keptHere = SingleInstance().tryClaim(target);
        owner.join();
        QVERIFY(!keptHere);
        QVERIFY(received == target.raw.toUtf8() + '\n');
    }

    // The owner took the link and exits right after its answer. Many rounds,
    // because the two can reach the sender together or one after the other.
    void anAnswerRightBeforeTheOwnerExitsCounts()
    {
        for (int round = 0; round < 200; ++round) {
            QSemaphore listening;
            std::thread owner([&] {
                QLocalServer server;
                const bool ready = server.listen(m_socket);
                listening.release();
                if (ready)
                    serveOne(server, kAnswer);
            });
            listening.acquire();
            const bool keptHere = SingleInstance().tryClaim(link(), 30000);
            owner.join();
            QVERIFY2(!keptHere, qPrintable(QStringLiteral("round %1").arg(round)));
        }
    }

    // The line fits into the socket, so sending it proves nothing.
    void aHungOwnerDoesNotKeepTheLink()
    {
        QLocalServer hung;
        QVERIFY2(hung.listen(m_socket), qPrintable(hung.errorString()));
        QVERIFY(SingleInstance().tryClaim(link(), 1000));
        QVERIFY(QFile::exists(m_socket));
    }

    void anOwnerThatExitsWithoutAnAnswerLeavesTheLink_data()
    {
        QTest::addColumn<bool>("reads");
        QTest::newRow("before reading it") << false;
        QTest::newRow("after reading it") << true;
    }

    // The sender becomes the next owner, so more links find it.
    void anOwnerThatExitsWithoutAnAnswerLeavesTheLink()
    {
        QFETCH(bool, reads);
        QSemaphore listening;
        std::thread owner([&] {
            QLocalServer server;
            server.listen(m_socket);
            listening.release();
            if (reads)
                serveOne(server, {});
            else
                server.waitForNewConnection(30000);
        });
        listening.acquire();
        SingleInstance next;
        const bool keptHere = next.tryClaim(link(), 30000);
        owner.join();
        QVERIFY(keptHere);
        QLocalSocket another;
        another.connectToServer(m_socket);
        QVERIFY(another.waitForConnected());
    }

    void severalLinksAreAnsweredOneByOne()
    {
        SingleInstance owner;
        QVERIFY(owner.tryClaim(link()));
        QLocalSocket client;
        QStringList arrived;
        connect(&owner, &SingleInstance::targetArrived, this, [&](const QString &url) {
            arrived << url;
            // Not told before the link has a place here.
            client.waitForReadyRead(0);
            QCOMPARE(client.bytesAvailable(), 0);
        });
        client.connectToServer(m_socket);
        QVERIFY(client.waitForConnected());
        client.write("https://one.test/\nhttps://two.test/\nhttps://thr");
        QTRY_COMPARE(client.bytesAvailable(), 2 * kAnswer.size());
        QCOMPARE(client.readAll(), kAnswer + kAnswer);
        client.write("ee.test/\n");
        QTRY_COMPARE(client.bytesAvailable(), kAnswer.size());
        QCOMPARE(client.readAll(), kAnswer);
        QCOMPARE(arrived, QStringList({QStringLiteral("https://one.test/"),
                                       QStringLiteral("https://two.test/"),
                                       QStringLiteral("https://three.test/")}));
    }

    void aLinkIsHandedOverOnce()
    {
        SingleInstance owner;
        QVERIFY(owner.tryClaim(link()));
        QSignalSpy arrived(&owner, &SingleInstance::targetArrived);
        std::atomic_int keptHere = -1;
        std::thread sender([&] {
            keptHere = SingleInstance().tryClaim(link(QStringLiteral("https://sent.test/")), 30000);
        });
        QTRY_VERIFY_WITH_TIMEOUT(keptHere != -1, 40000);
        sender.join();
        QCOMPARE(keptHere, 0);
        QCOMPARE(arrived.size(), 1);
        QCOMPARE(arrived.at(0).at(0).toString(), QStringLiteral("https://sent.test/"));
    }

    void anOwnerThatIsLeavingDoesNotAnswer_data()
    {
        QTest::addColumn<bool>("accepted");
        QTest::newRow("connection still waiting") << false;
        QTest::newRow("connection open") << true;
    }

    void anOwnerThatIsLeavingDoesNotAnswer()
    {
        QFETCH(bool, accepted);
        SingleInstance owner;
        QVERIFY(owner.tryClaim(link()));
        QSignalSpy arrived(&owner, &SingleInstance::targetArrived);
        QLocalSocket client;
        client.connectToServer(m_socket);
        QVERIFY(client.waitForConnected());
        if (accepted)
            QCoreApplication::processEvents();
        client.write("https://late.test/\n");
        QVERIFY(client.waitForBytesWritten());
        owner.leave();
        QVERIFY(!QFile::exists(m_socket));
        QTRY_COMPARE(client.state(), QLocalSocket::UnconnectedState);
        QCOMPARE(client.readAll(), QByteArray());
        QCOMPARE(arrived.size(), 0);
    }
};

QTEST_GUILESS_MAIN(SocketHandoffTest)
#include "socket-handoff.moc"
