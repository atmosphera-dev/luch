#include "channel.h"
#include "platform.h"
#include "runtimepaths.h"
#include "singleinstance.h"
#include "target.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QTemporaryDir>
#include <QtTest>

#include <functional>

using namespace Luch;

namespace {
// Stands in for the platform.
struct FakePlatform {
    std::function<Platform::ChannelOwner()> owner;
    bool lockIsFree = true;
    bool oneServer = true;
    QString lockDirectory;
} fake;
} // namespace

Platform::InstanceClaim Platform::tryClaimSingleInstance(SingleInstance *, const QString &)
{
    return InstanceClaim::Unavailable;
}

QString Platform::channelName()
{
    return QStringLiteral("luch-test-%1").arg(QCoreApplication::applicationPid());
}

QString Platform::lockPath(const QString &name)
{
    return fake.lockDirectory + QLatin1Char('/') + name + QStringLiteral(".lock");
}

bool Platform::takeLock(QLockFile &lock, int waitMs)
{
    return fake.lockIsFree && lock.tryLock(waitMs);
}

void Platform::protectChannel(QLocalServer &) {}

bool Platform::channelHasOneServer()
{
    return fake.oneServer;
}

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
    return fake.owner();
}

// What a starting Luch does with its link depends on who has the channel.
class ChannelOwnerTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_directory;

    static Target link()
    {
        Target target;
        target.raw = target.urlForm = QStringLiteral("https://example.test/secret");
        return target;
    }

    static bool somebodyListens()
    {
        QLocalSocket probe;
        probe.connectToServer(Platform::channelName());
        return probe.waitForConnected(1000);
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(m_directory.isValid());
        fake = {};
        fake.lockDirectory = m_directory.path();
        fake.owner = [] { return Platform::ChannelOwner::ThisUser; };
    }

    void somebodyElseDoesNotGetTheLink()
    {
        fake.owner = [] { return Platform::ChannelOwner::SomebodyElse; };
        QLocalServer foreign;
        QVERIFY2(foreign.listen(Platform::channelName()), qPrintable(foreign.errorString()));
        QVERIFY(SingleInstance().tryClaim(link(), 30000));
        QVERIFY(foreign.isListening());
        QVERIFY(foreign.waitForNewConnection(30000));
        QLocalSocket *const connection = foreign.nextPendingConnection();
        QTRY_COMPARE_WITH_TIMEOUT(connection->state(), QLocalSocket::UnconnectedState, 30000);
        QCOMPARE(connection->readAll(), QByteArray());
    }

    void theSenderTakesThePlaceOfAnOwnerThatIsGone()
    {
        QLocalServer previous;
        QVERIFY2(previous.listen(Platform::channelName()), qPrintable(previous.errorString()));
        fake.owner = [&previous] {
            previous.close();
            return Platform::ChannelOwner::Gone;
        };
        SingleInstance next;
        QVERIFY(next.tryClaim(link(), 30000));
        QVERIFY(!previous.isListening());
        QVERIFY(somebodyListens());
    }

    void ownersThatKeepGoingAwayDoNotKeepTheLink()
    {
        QLocalServer foreign;
        QVERIFY2(foreign.listen(Platform::channelName()), qPrintable(foreign.errorString()));
        int asked = 0;
        fake.owner = [&asked] {
            ++asked;
            return Platform::ChannelOwner::Gone;
        };
        QVERIFY(SingleInstance().tryClaim(link(), 200));
        QVERIFY(asked > 0);
    }

    void withoutTheLockOnlyASingleServerMayListen_data()
    {
        QTest::addColumn<bool>("oneServer");
        QTest::newRow("a second one would fail") << true;
        QTest::newRow("several are possible") << false;
    }

    void withoutTheLockOnlyASingleServerMayListen()
    {
        QFETCH(bool, oneServer);
        fake.lockIsFree = false;
        fake.oneServer = oneServer;
        SingleInstance single;
        QVERIFY(single.tryClaim(link(), 30000)); // the link stays here in any case
        QCOMPARE(somebodyListens(), oneServer);
    }
};

QTEST_GUILESS_MAIN(ChannelOwnerTest)
#include "channel-owner.moc"
