#include "channel-state.h"
#include "platform.h"
#include "runtimepaths.h"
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

#ifdef Q_OS_WIN
#    include <qt_windows.h>
#else
#    include <fcntl.h>
#    include <sys/stat.h>
#    include <unistd.h>
#endif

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

#ifdef Q_OS_WIN
// Another process that holds the lock. Its file names a process that does not
// exist, so everybody who tries the lock wants to remove it. For that QLockFile
// creates a second file beside it, which shows here. The removal fails, because
// the file is open.
class HeldLock
{
public:
    explicit HeldLock(const QString &path)
        : m_path(QDir::toNativeSeparators(path).toStdWString())
        , m_removal(QFileInfo(path).fileName() + QStringLiteral(".rmlock"))
    {
        const auto directory = QDir::toNativeSeparators(QFileInfo(path).path()).toStdWString();
        m_directory = CreateFileW(directory.c_str(), FILE_LIST_DIRECTORY,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
                                  nullptr);
        m_change.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        m_file = CreateFileW(m_path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ,
                             nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        const QByteArray nobody("2147483644\nnobody\n\n\n\n");
        DWORD written = 0;
        m_held = m_file != INVALID_HANDLE_VALUE
            && WriteFile(m_file, nobody.constData(), DWORD(nobody.size()), &written, nullptr)
            && watch();
    }

    ~HeldLock()
    {
        release();
        DWORD ignored = 0;
        if (CancelIoEx(m_directory, &m_change))
            GetOverlappedResult(m_directory, &m_change, &ignored, TRUE);
        CloseHandle(m_directory);
        CloseHandle(m_change.hEvent);
    }

    bool isHeld() const { return m_held; }

    // True once somebody has tried the lock, and tried it again after that.
    bool waitForWaiter()
    {
        return QTest::qWaitFor([this] { return tries() >= 2; }, 30000);
    }

    void release()
    {
        if (!std::exchange(m_held, false))
            return;
        CloseHandle(m_file);
        // Unless a waiter was faster.
        while (!DeleteFileW(m_path.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND)
            Sleep(1);
    }

private:
    Q_DISABLE_COPY(HeldLock)

    bool watch()
    {
        return ReadDirectoryChangesW(m_directory, m_changes, sizeof m_changes, FALSE,
                                     FILE_NOTIFY_CHANGE_FILE_NAME, nullptr, &m_change, nullptr);
    }

    int tries()
    {
        DWORD size = 0;
        while (GetOverlappedResult(m_directory, &m_change, &size, FALSE)) {
            for (DWORD at = 0; size > 0;) {
                const auto *change =
                    reinterpret_cast<const FILE_NOTIFY_INFORMATION *>(m_changes + at);
                const auto name = QString::fromWCharArray(
                    change->FileName, change->FileNameLength / sizeof(wchar_t));
                if (change->Action == FILE_ACTION_ADDED && name == m_removal)
                    ++m_tries;
                if (change->NextEntryOffset == 0)
                    break;
                at += change->NextEntryOffset;
            }
            if (!watch())
                break;
        }
        return m_tries;
    }

    std::wstring m_path;
    QString m_removal;
    HANDLE m_directory = INVALID_HANDLE_VALUE;
    HANDLE m_file = INVALID_HANDLE_VALUE;
    OVERLAPPED m_change{};
    alignas(DWORD) char m_changes[4096];
    int m_tries = 0;
    bool m_held = false;
};
#else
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
#endif

} // namespace

// What a second Luch reports about the link it hands to the first one.
class SocketHandoffTest : public QObject
{
    Q_OBJECT

    // No longer name: a socket path has room for 103 characters on macOS, and the
    // default temporary directory there takes 48.
    QTemporaryDir m_home{QDir::tempPath() + QStringLiteral("/XXXXXX")};
    QString m_socket;
    QString m_lock;

private Q_SLOTS:
    void initTestCase()
    {
        const QString config = testConfigHome(m_home);
        QVERIFY(!config.isEmpty());
        qputenv("XDG_RUNTIME_DIR", QFile::encodeName(m_home.path()));
        m_socket = Platform::channelName();
        m_lock = Platform::lockPath(QStringLiteral("luch.sock"));
        QVERIFY(m_lock.startsWith(m_home.path()) || m_lock.startsWith(config));
        QVERIFY(QDir().mkpath(QFileInfo(m_lock).path()));
    }

    void aLinkThatWasNotSentStaysHere()
    {
        QLocalServer hung; // accepts connections and never reads
        QVERIFY2(hung.listen(m_socket), qPrintable(hung.errorString()));
        QVERIFY(SingleInstance().tryClaim(longLink(), 1000));
        // The other one may recover, so its socket is not taken away.
        QVERIFY(hung.isListening());
        QVERIFY(channelExists(m_socket));
    }

    // Another process holds the lock until it listens: that one is the owner,
    // whatever its socket looked like before.
    void aClaimWaitsForTheOneInProgress()
    {
#ifdef Q_OS_WIN
        const bool leftBehind = false; // a pipe ends with its process
#else
        const bool leftBehind = true;
        QFile leftover(m_socket); // nobody answers here
        QVERIFY(leftover.open(QIODevice::WriteOnly));
        leftover.close();
#endif
        HeldLock other(m_lock);
        QVERIFY(other.isHeld());
        bool keptHere = true;
        std::thread second([&] { keptHere = SingleInstance().tryClaim(link()); });
        const bool waiting = other.waitForWaiter();
        const bool untouched = channelExists(m_socket) == leftBehind;
        QLocalServer owner;
        QLocalServer::removeServer(m_socket);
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
        HeldLock other(m_lock);
        const bool locked = other.isHeld();
        leave.release();
        const bool waiting = other.waitForWaiter();
        const bool kept = channelExists(m_socket);
        other.release();
        owner.join();
        QVERIFY(keptHere);
        QVERIFY(locked);
        QVERIFY(waiting);
        QVERIFY(kept);
        QVERIFY(!channelExists(m_socket));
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

#ifdef Q_OS_WIN
    // Its pipe has room for one connection, and that is taken.
    void aHungOwnerWithoutRoomStaysTheOwner()
    {
        QLocalServer hung;
        hung.setListenBacklogSize(1);
        QVERIFY2(hung.listen(m_socket), qPrintable(hung.errorString()));
        QLocalSocket waiting;
        waiting.connectToServer(m_socket);
        QVERIFY(waiting.waitForConnected());
        SingleInstance single;
        QVERIFY(single.tryClaim(link(), 1000));
        waiting.abort();
        hung.close();
        QVERIFY(!channelExists(m_socket)); // no second server on its name
    }

    // A pipe can report the answer and the end before it reports that the link
    // was written. Here it never does, because the owner stops reading.
    void anAnswerCountsBeforeTheWriteIsDone()
    {
        QSemaphore listening;
        std::thread owner([&] {
            QLocalServer server;
            const bool ready = server.listen(m_socket);
            listening.release();
            if (!ready || !server.waitForNewConnection(30000))
                return;
            QLocalSocket *const client = server.nextPendingConnection();
            client->setReadBufferSize(1);
            client->write(kAnswer);
            client->waitForBytesWritten();
        });
        listening.acquire();
        const bool keptHere = SingleInstance().tryClaim(longLink(), 30000);
        owner.join();
        QVERIFY(!keptHere);
    }
#endif

    // The line fits into the socket, so sending it proves nothing.
    void aHungOwnerDoesNotKeepTheLink()
    {
        QLocalServer hung;
        QVERIFY2(hung.listen(m_socket), qPrintable(hung.errorString()));
        QVERIFY(SingleInstance().tryClaim(link(), 1000));
        QVERIFY(channelExists(m_socket));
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
        qint64 read = 0;
        connect(&owner, &SingleInstance::targetArrived, this, [&](const QString &url) {
            // Not told before the link has a place here. The links before this one
            // have theirs, and their answers can be here already.
            client.waitForReadyRead(0);
            QVERIFY(read + client.bytesAvailable() <= arrived.size() * kAnswer.size());
            arrived << url;
        });
        client.connectToServer(m_socket);
        QVERIFY(client.waitForConnected());
        client.write("https://one.test/\nhttps://two.test/\nhttps://thr");
        QTRY_COMPARE(client.bytesAvailable(), 2 * kAnswer.size());
        QCOMPARE(client.readAll(), kAnswer + kAnswer);
        read = 2 * kAnswer.size();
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
            QTRY_VERIFY(owner.findChild<QLocalSocket *>());
        client.write("https://late.test/\n");
#ifdef Q_OS_WIN
        if (accepted) // a pipe holds nothing that nobody reads
#endif
        QVERIFY(client.waitForBytesWritten());
        owner.leave();
        QVERIFY(!channelExists(m_socket));
        QTRY_COMPARE(client.state(), QLocalSocket::UnconnectedState);
        QCOMPARE(client.readAll(), QByteArray());
        QCOMPARE(arrived.size(), 0);
    }
};

QTEST_GUILESS_MAIN(SocketHandoffTest)
#include "socket-handoff.moc"
