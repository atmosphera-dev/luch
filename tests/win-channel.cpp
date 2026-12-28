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

#include <atomic>
#include <thread>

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

    // The administrator's picker would start programs with these rights.
    void anAdministratorHasAChannelOfItsOwn()
    {
        const QString suffix = QStringLiteral("-admin");
        QCOMPARE(Platform::channelName().endsWith(suffix), isElevated());
        QVERIFY(!Platform::channelBase().contains(suffix));
        QVERIFY(Platform::channelName().startsWith(Platform::channelBase()));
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

    // Links opened together are shown in this order.
    void whoeverWaitsGetsTheLockBeforeALaterProcess()
    {
        const QString config = testConfigHome(testProfile.path());
        QVERIFY(!config.isEmpty());
        QLockFile owner(Platform::lockPath(QStringLiteral("a")));
        QVERIFY(Platform::takeLock(owner, 0));
        QLockFile waiting(owner.fileName());
        std::atomic_bool taken = false;
        std::thread earlier([&] { taken = Platform::takeLock(waiting, 10000); });
        const auto join = qScopeGuard([&earlier] { earlier.join(); });
        QThread::msleep(1700); // long enough for a wait that gets longer each time
        QVERIFY(!taken);
        owner.unlock();
        QThread::msleep(700); // now a later process starts
        QLockFile later(owner.fileName());
        QVERIFY(!Platform::takeLock(later, 0));
        QVERIFY(taken);
    }

    // Not even without waiting for an owner: a tray that starts while the last
    // one ends would think that no lock can be written here.
    void aLockThatIsBeingDeletedIsNotDenied()
    {
        const QString config = testConfigHome(testProfile.path());
        QVERIFY(!config.isEmpty());
        QLockFile lock(Platform::lockPath(QStringLiteral("a")));
        QVERIFY(Platform::takeLock(lock, 0)); // creates the directory
        lock.unlock();

        const std::wstring path = QDir::toNativeSeparators(lock.fileName()).toStdWString();
        const auto open = [&path](DWORD access, DWORD creation) {
            return CreateFileW(path.c_str(), access,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                               creation, FILE_ATTRIBUTE_NORMAL, nullptr);
        };
        const HANDLE reader = open(GENERIC_READ, CREATE_NEW);
        QVERIFY(reader != INVALID_HANDLE_VALUE);
        const HANDLE deleter = open(DELETE, OPEN_EXISTING);
        QVERIFY(deleter != INVALID_HANDLE_VALUE);
        FILE_DISPOSITION_INFO deletion{TRUE};
        QVERIFY(SetFileInformationByHandle(deleter, FileDispositionInfo, &deletion,
                                           sizeof deletion));
        CloseHandle(deleter);
        // The name stays taken until the last handle is closed.
        QVERIFY(!lock.tryLock(0));
        QCOMPARE(lock.error(), QLockFile::PermissionError);
        std::thread end([reader] {
            Sleep(20);
            CloseHandle(reader);
        });
        const bool taken = Platform::takeLock(lock, 0);
        end.join();
        QVERIFY(taken);
    }

    void otherUsersAreNotTakenForThisOne()
    {
        QCOMPARE(userOfProcess(GetCurrentProcessId()), ownUser());
        QCOMPARE(userOfProcess(0), QString());
        QVERIFY(userOfProcess(4) != ownUser()); // Windows itself
    }

    // What a server could do in our name.
    void aServerOnlyLearnsWhoConnects()
    {
        QLocalServer server;
        Platform::protectChannel(server);
        QVERIFY2(server.listen(Platform::channelName()), qPrintable(server.errorString()));
        QLocalSocket client;
        QCOMPARE(Platform::connectToOwner(client, Platform::channelName(), 1000),
                 Platform::Connection::Made);
        QCOMPARE(Platform::identifyOwner(client), Platform::ChannelOwner::ThisUser);
        QVERIFY(server.waitForNewConnection(30000));
        QLocalSocket *const connection = server.nextPendingConnection();
        client.write("a\n"); // Windows asks for something to be read first
        QTRY_VERIFY(connection->canReadLine());
        connection->readLine();
        QVERIFY(ImpersonateNamedPipeClient(
            reinterpret_cast<HANDLE>(connection->socketDescriptor())));
        HANDLE token = nullptr;
        const bool opened = OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &token);
        RevertToSelf();
        QVERIFY(opened);
        SECURITY_IMPERSONATION_LEVEL level{};
        DWORD size = 0;
        const bool known = GetTokenInformation(token, TokenImpersonationLevel, &level,
                                               sizeof level, &size);
        CloseHandle(token);
        QVERIFY(known);
        QCOMPARE(int(level), int(SecurityIdentification));
    }

    void nobodyListens()
    {
        QLocalSocket client;
        QCOMPARE(Platform::connectToOwner(client, Platform::channelName(), 1000),
                 Platform::Connection::NoServer);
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

    // As from another user, but made by this process.
    void aPipeOfAnotherOwnerIsNotTrusted()
    {
        SECURITY_ATTRIBUTES access{sizeof access, nullptr, FALSE};
        QVERIFY(ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"O:BAD:(A;;GA;;;WD)", SDDL_REVISION_1, &access.lpSecurityDescriptor, nullptr));
        const auto release = qScopeGuard([&access] { LocalFree(access.lpSecurityDescriptor); });
        const QString name = QStringLiteral("\\\\.\\pipe\\") + Platform::channelName();
        const HANDLE pipe = CreateNamedPipeW(
            name.toStdWString().c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_BYTE, 1, 0, 0, 0, &access);
        if (pipe == INVALID_HANDLE_VALUE && !qEnvironmentVariableIsSet("CI"))
            QSKIP("Only an administrator can make a pipe for the administrators.");
        QVERIFY(pipe != INVALID_HANDLE_VALUE);
        const auto close = qScopeGuard([pipe] { CloseHandle(pipe); });
        QLocalSocket client;
        client.connectToServer(Platform::channelName());
        QVERIFY(client.waitForConnected());
        QCOMPARE(Platform::identifyOwner(client), Platform::ChannelOwner::SomebodyElse);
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
