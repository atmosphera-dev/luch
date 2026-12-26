#include "channel.h"
#include "runtimepaths.h"
#include "test-config-home.h"
#include "useridentity_win.h"

#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QScopeGuard>
#include <QtTest>

#include <qt_windows.h>

#include <aclapi.h>
#include <sddl.h>

using namespace Luch;

// Pipe names are shared by all users of a machine.
class WindowsChannelTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void namesBelongToOneUserAndSession()
    {
        const QString config = testConfigHome(testProfile.path());
        QVERIFY(!config.isEmpty());
        QVERIFY(ownUser().startsWith(QStringLiteral("S-1-")));
        const QString who = QStringLiteral("%1-%2").arg(ownUser()).arg(ownSession());
        QVERIFY(Platform::channelName().contains(who));
        QVERIFY(!Platform::channelName().contains(QLatin1Char('\\')));

        const QFileInfo lock(Platform::lockPath(QStringLiteral("a")));
        QCOMPARE(lock.path(), config + QStringLiteral("/luch/run"));
        QCOMPARE(lock.fileName(), QStringLiteral("a-%1.lock").arg(who));
        QVERIFY(Platform::lockPath(QStringLiteral("b")) != lock.filePath());
    }

    void theLockCreatesItsDirectoryAndKeepsOthersOut()
    {
        const QString config = testConfigHome(testProfile.path());
        QVERIFY(!config.isEmpty());
        QLockFile first(Platform::lockPath(QStringLiteral("a")));
        QVERIFY(Platform::takeLock(first, 0));
        QLockFile second(Platform::lockPath(QStringLiteral("a")));
        QVERIFY(!Platform::takeLock(second, 0));
        QCOMPARE(second.error(), QLockFile::LockFailedError);
        first.unlock();
        QVERIFY(Platform::takeLock(second, 0));
    }

    void otherUsersAreNotTakenForThisOne()
    {
        QCOMPARE(userOfProcess(GetCurrentProcessId()), ownUser());
        QCOMPARE(userOfProcess(0), QString());
        QVERIFY(userOfProcess(4) != ownUser()); // Windows itself
    }

    void theOwnerIsIdentifiedWhileItLives()
    {
        QLocalServer server;
        Platform::protectChannel(server);
        QVERIFY2(server.listen(Platform::channelName()), qPrintable(server.errorString()));
        QLocalSocket client;
        client.connectToServer(Platform::channelName());
        QVERIFY(client.waitForConnected());
        QCOMPARE(Platform::identifyOwner(client), Platform::ChannelOwner::ThisUser);
    }

    void onlyThisUserMayConnect()
    {
        QLocalServer server;
        Platform::protectChannel(server);
        QVERIFY2(server.listen(Platform::channelName()), qPrintable(server.errorString()));
        QLocalSocket client;
        client.connectToServer(Platform::channelName());
        QVERIFY(client.waitForConnected());

        PACL allowed = nullptr;
        PSECURITY_DESCRIPTOR security = nullptr;
        QCOMPARE(GetSecurityInfo(reinterpret_cast<HANDLE>(client.socketDescriptor()),
                                 SE_KERNEL_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr,
                                 &allowed, nullptr, &security),
                 DWORD(ERROR_SUCCESS));
        const auto release = qScopeGuard([security] { LocalFree(security); });
        QVERIFY(allowed);
        QCOMPARE(int(allowed->AceCount), 1);
        void *entry = nullptr;
        QVERIFY(GetAce(allowed, 0, &entry));
        LPWSTR sid = nullptr;
        QVERIFY(ConvertSidToStringSidW(&static_cast<ACCESS_ALLOWED_ACE *>(entry)->SidStart, &sid));
        QCOMPARE(QString::fromWCharArray(sid), ownUser());
        LocalFree(sid);
    }

    // Why the lock and not the pipe decides who owns the channel.
    void severalServersCanListen()
    {
        QLocalServer first;
        QLocalServer second;
        QVERIFY(first.listen(Platform::channelName()));
        QVERIFY(second.listen(Platform::channelName()));
        QVERIFY(!Platform::channelHasOneServer());
    }
};

QTEST_GUILESS_MAIN(WindowsChannelTest)
#include "win-channel.moc"
