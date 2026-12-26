#include "channel.h"
#include "runningtray_win.h"
#include "runtimepaths.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QScopeGuard>
#include <QtTest>

#include <atomic>
#include <functional>
#include <thread>

using namespace Luch;

namespace {
std::function<Platform::ChannelOwner()> owner; // stands in for Windows
} // namespace

QString Platform::channelName()
{
    return QStringLiteral("luch-test-%1").arg(QCoreApplication::applicationPid());
}

void Platform::protectChannel(QLocalServer &) {}

Platform::Connection Platform::connectToOwner(QLocalSocket &socket, const QString &name,
                                              int waitMs)
{
    socket.connectToServer(name);
    if (socket.waitForConnected(waitMs))
        return Connection::Made;
    return socket.error() == QLocalSocket::ServerNotFoundError ? Connection::NoServer
                                                               : Connection::Refused;
}

Platform::ChannelOwner Platform::identifyOwner(const QLocalSocket &)
{
    return owner();
}

// What a second start does depends on the state of the tray. It always ends, and
// never without saying who shows a window.
class RunningTrayTest : public QObject
{
    Q_OBJECT

    static constexpr int kLong = 60000;

    // A second start, in a thread because it waits for the tray.
    struct SecondStart {
        explicit SecondStart(const std::function<bool()> &takeItsPlace, int limitMs = kLong)
            : thread([this, takeItsPlace, limitMs] {
                result = openRunningTray(takeItsPlace, limitMs);
                ended = true;
            })
        {
        }
        ~SecondStart() { thread.join(); }

        std::atomic<bool> ended = false;
        std::atomic<RunningTray> result = RunningTray::Opened;
        std::thread thread; // the last one: it uses the others
    };

private Q_SLOTS:
    void init()
    {
        owner = [] { return Platform::ChannelOwner::ThisUser; };
    }

    void theTrayOpensItsSettings()
    {
        int opened = 0;
        const auto tray = listenAsTray([&opened] { ++opened; });
        QVERIFY(tray);
        std::atomic<int> attempts = 0;
        for (int i = 1; i <= 2; ++i) {
            SecondStart second([&attempts] { return ++attempts, false; });
            QTRY_VERIFY_WITH_TIMEOUT(second.ended, 30000);
            QCOMPARE(second.result.load(), RunningTray::Opened);
            QCOMPARE(opened, i);
        }
        QCOMPARE(attempts.load(), 0);
    }

    // It has the lock, but no pipe yet.
    void aStartingTrayIsReachedLater()
    {
        std::atomic<int> attempts = 0;
        SecondStart second([&attempts] { return ++attempts, false; });
        QTRY_VERIFY_WITH_TIMEOUT(attempts > 2, 30000);
        QVERIFY(!second.ended);
        int opened = 0;
        const auto tray = listenAsTray([&opened] { ++opened; });
        QVERIFY(tray);
        QTRY_VERIFY_WITH_TIMEOUT(second.ended, 30000);
        QCOMPARE(second.result.load(), RunningTray::Opened);
        QCOMPARE(opened, 1);
    }

    // It has no pipe any more, and then no lock.
    void thePlaceOfAnEndedTrayIsTaken()
    {
        std::atomic<bool> locked = true;
        std::atomic<int> attempts = 0;
        SecondStart second([&] { return ++attempts, !locked; });
        QTRY_VERIFY_WITH_TIMEOUT(attempts > 2, 30000);
        QVERIFY(!second.ended);
        locked = false;
        QTRY_VERIFY_WITH_TIMEOUT(second.ended, 30000);
        QCOMPARE(second.result.load(), RunningTray::Ended);
    }

    // The request has reached it, but it ends without an answer.
    void aTrayThatEndsMeanwhileIsNotTheAnswer()
    {
        auto tray = std::make_unique<QLocalServer>();
        QVERIFY(tray->listen(trayChannelName()));
        std::atomic<int> attempts = 0;
        SecondStart second([&attempts] { return ++attempts > 0; });
        QTRY_VERIFY_WITH_TIMEOUT(tray->hasPendingConnections(), 30000);
        QLocalSocket *const connection = tray->nextPendingConnection();
        QTRY_VERIFY_WITH_TIMEOUT(connection->canReadLine(), 30000);
        QVERIFY(!second.ended);
        QCOMPARE(attempts.load(), 0);
        tray.reset();
        QTRY_VERIFY_WITH_TIMEOUT(second.ended, 30000);
        QCOMPARE(second.result.load(), RunningTray::Ended);
    }

    void aTrayThatIsGoneBeforeItIsAskedIsNotTheAnswer()
    {
        owner = [] { return Platform::ChannelOwner::Gone; };
        QLocalServer tray;
        QVERIFY(tray.listen(trayChannelName()));
        std::atomic<int> attempts = 0;
        SecondStart second([&attempts] { return ++attempts > 2; });
        QTRY_VERIFY_WITH_TIMEOUT(second.ended, 30000);
        QCOMPARE(second.result.load(), RunningTray::Ended);
    }

    // Nobody reads the pipe while this thread waits.
    void aHungTrayDoesNotHoldTheSecondStart()
    {
        int opened = 0;
        const auto tray = listenAsTray([&opened] { ++opened; });
        QVERIFY(tray);
        std::atomic<int> attempts = 0;
        QCOMPARE(openRunningTray([&attempts] { return ++attempts, false; }, 200),
                 RunningTray::Unanswered);
        QCOMPARE(attempts.load(), 0);
        QCOMPARE(opened, 0);
    }

    // For example one that hangs before it listens.
    void aTrayWithoutAPipeDoesNotHoldTheSecondStart()
    {
        std::atomic<int> attempts = 0;
        QCOMPARE(openRunningTray([&attempts] { return ++attempts, false; }, 200),
                 RunningTray::Unanswered);
        QVERIFY(attempts > 0);
    }

    void somebodyElseIsNotAsked()
    {
        owner = [] { return Platform::ChannelOwner::SomebodyElse; };
        QLocalServer foreign;
        QVERIFY(foreign.listen(trayChannelName()));
        QCOMPARE(openRunningTray([] { return false; }, kLong), RunningTray::Unanswered);
        QVERIFY(foreign.waitForNewConnection(30000));
        QLocalSocket *const connection = foreign.nextPendingConnection();
        QTRY_COMPARE_WITH_TIMEOUT(connection->state(), QLocalSocket::UnconnectedState, 30000);
        QCOMPARE(connection->readAll(), QByteArray());
    }

    void otherRequestsOpenNothing()
    {
        int opened = 0;
        const auto tray = listenAsTray([&opened] { ++opened; });
        QVERIFY(tray);
        QLocalSocket client;
        client.connectToServer(trayChannelName());
        QVERIFY(client.waitForConnected());
        client.write("https://a.test/\n");
        QTRY_VERIFY_WITH_TIMEOUT(client.canReadLine(), 30000);
        QCOMPARE(opened, 0);
    }
};

QTEST_GUILESS_MAIN(RunningTrayTest)
#include "win-running-tray.moc"
