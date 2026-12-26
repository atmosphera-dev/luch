#include "registration_win.h"
#include "runningtray_win.h"
#include "test-config-home.h"
#include "traylock.h"
#include "win-registry.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QMap>
#include <QProcess>
#include <QtTest>

#include <algorithm>
#include <array>
#include <optional>

#include <tlhelp32.h>

using namespace Luch;

// The real tray, with folders and a registration of its own.
class WindowsTrayTest : public QObject
{
    Q_OBJECT

    std::optional<TestRegistry> m_registry;
    QString m_config;

    static void start(QProcess &luch, const QStringList &arguments)
    {
        luch.setProcessChannelMode(QProcess::MergedChannels);
        luch.start(QStringLiteral(LUCH_EXECUTABLE), arguments);
    }

    static void stop(QProcess &luch)
    {
        luch.kill();
        QVERIFY(luch.waitForFinished());
    }

    static QString program() { return QStringLiteral(LUCH_EXECUTABLE); }

    // Luch reports each frame that a window draws, see initTestCase().
    static bool showsAWindow(QProcess &luch, QByteArray &log)
    {
        return (log += luch.readAll()).contains("Frame rendered with");
    }

    // All threads of a process, as a program that hangs looks from outside.
    static bool suspend(const QProcess &luch, bool hang)
    {
        using Change = LONG(NTAPI *)(HANDLE);
        const auto change = reinterpret_cast<Change>(reinterpret_cast<void *>(
            GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                           hang ? "NtSuspendProcess" : "NtResumeProcess")));
        const HANDLE process =
            OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, DWORD(luch.processId()));
        const bool done = change && process && change(process) == 0;
        CloseHandle(process);
        return done;
    }

    // As "Quit Luch" in its menu does. Qt ends its event loop on this message,
    // which only the first thread of the process reads.
    static bool quit(const QProcess &luch)
    {
        const HANDLE threads = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        THREADENTRY32 entry{};
        entry.dwSize = sizeof entry;
        DWORD first = 0;
        ULONGLONG firstStart = 0;
        for (BOOL more = Thread32First(threads, &entry); more;
             more = Thread32Next(threads, &entry)) {
            if (entry.th32OwnerProcessID != DWORD(luch.processId()))
                continue;
            const HANDLE thread =
                OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ThreadID);
            FILETIME created{}, exited{}, kernel{}, user{};
            if (GetThreadTimes(thread, &created, &exited, &kernel, &user)) {
                const ULONGLONG start =
                    ULONGLONG(created.dwHighDateTime) << 32 | created.dwLowDateTime;
                if (first == 0 || start < firstStart) {
                    first = entry.th32ThreadID;
                    firstStart = start;
                }
            }
            CloseHandle(thread);
        }
        CloseHandle(threads);
        return first != 0 && PostThreadMessageW(first, WM_QUIT, 0, 0);
    }

    // Until the tray takes requests.
    static bool waitForTray()
    {
        return QTest::qWaitFor([] {
            QLocalSocket probe;
            probe.connectToServer(trayChannelName());
            return probe.waitForConnected();
        }, 30000);
    }

    bool isRegisteredNow() const { return isRegistered(m_registry->root(), program()); }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("QT_QUICK_BACKEND", "software");
        qputenv("QT_LOGGING_RULES", "qt.scenegraph.time.renderloop.debug=true");
        qputenv("QT_FORCE_STDERR_LOGGING", "1");
    }

    void init()
    {
        m_registry.emplace();
        m_config = testConfigHome(testProfile.path());
        QVERIFY(!m_config.isEmpty());
    }
    void cleanup() { m_registry.reset(); }

    void theTrayRegistersLuchOnce()
    {
        QProcess first;
        start(first, {QStringLiteral("--daemon")});
        QTRY_VERIFY_WITH_TIMEOUT(isRegisteredNow(), 30000);
        QCOMPARE(first.state(), QProcess::Running);
        stop(first);

        // The next tray finds it right. It repairs only what is missing.
        const QString browser = QStringLiteral("Software\\Clients\\StartMenuInternet\\Luch");
        const QString page = QStringLiteral("Software\\Classes\\LuchHTML");
        QVERIFY(m_registry->setText(page, {}, QStringLiteral("something else")));
        QMap<QString, quint64> written;
        for (const RegistryValue &value : registrationValues(program())) {
            if (value.key != page)
                written.insert(value.key, m_registry->lastWrite(value.key));
        }
        QVERIFY(written.contains(browser));
        QTest::qWait(50);
        QProcess second;
        start(second, {QStringLiteral("--daemon")});
        QTRY_VERIFY_WITH_TIMEOUT(isRegisteredNow(), 30000);
        for (auto key = written.cbegin(); key != written.cend(); ++key)
            QCOMPARE(m_registry->lastWrite(key.key()), key.value());
        stop(second);
    }

    void aLinkDoesNotRegisterLuch()
    {
        QProcess picker;
        start(picker, {QStringLiteral("--report-claim"), QStringLiteral("https://a.test/")});
        QByteArray output;
        QTRY_VERIFY_WITH_TIMEOUT((output += picker.readAll()).contains("claim settled"), 30000);
        QCOMPARE(picker.state(), QProcess::Running);
        stop(picker);

        QProcess inspect;
        start(inspect, {QStringLiteral("--inspect"), QStringLiteral("https://a.test/")});
        QVERIFY(inspect.waitForFinished(30000));
        QCOMPARE(inspect.exitCode(), 0);
        QVERIFY(!m_registry->hasKey(QStringLiteral("Software")));
    }

    void aStartWithoutArgumentsIsTheTray()
    {
        QProcess tray;
        start(tray, {});
        QVERIFY(waitForTray());
        QTRY_VERIFY_WITH_TIMEOUT(isRegisteredNow(), 30000);
        QCOMPARE(tray.state(), QProcess::Running);
        QLockFile lock(trayLockPath());
        QVERIFY(!claimTray(lock));
        // An icon is all that the first start shows.
        QByteArray log;
        QVERIFY2(!showsAWindow(tray, log), log.constData());
        stop(tray);
    }

    void theSecondStartOpensTheSettingsOfTheTray()
    {
        QProcess tray;
        start(tray, {});
        QVERIFY(waitForTray());
        QProcess second;
        start(second, {});
        QVERIFY(second.waitForFinished(30000));
        QCOMPARE(second.exitCode(), 0);
        QCOMPARE(second.readAll().trimmed(), QByteArray("Luch is already running."));
        QByteArray log;
        QTRY_VERIFY2_WITH_TIMEOUT(showsAWindow(tray, log), log.constData(), 30000);
        QCOMPARE(tray.state(), QProcess::Running);
        stop(tray);
    }

    // The second daemon is no wish to see something.
    void aSecondDaemonOpensNothing()
    {
        QProcess tray;
        start(tray, {});
        QVERIFY(waitForTray());
        QProcess second;
        start(second, {QStringLiteral("--daemon")});
        QVERIFY(second.waitForFinished(30000));
        QCOMPARE(second.exitCode(), 0);
        QCOMPARE(second.readAll().trimmed(), QByteArray("Luch is already running."));
        QByteArray log;
        QVERIFY2(!showsAWindow(tray, log), log.constData());
        stop(tray);
    }

    void aHungTrayLeavesTheWindowToTheSecondStart()
    {
        QProcess tray;
        start(tray, {});
        QVERIFY(waitForTray());
        QVERIFY(suspend(tray, true));
        QProcess second;
        start(second, {});
        QByteArray log;
        QTRY_VERIFY2_WITH_TIMEOUT(showsAWindow(second, log), log.constData(), 60000);
        QVERIFY2(log.contains("does not answer"), log.constData());
        QCOMPARE(second.state(), QProcess::Running);
        QVERIFY(suspend(tray, false));
        stop(second);
        QCOMPARE(tray.state(), QProcess::Running);
        stop(tray);
    }

    // This process has the lock, as a tray does before it listens.
    void aStartingTrayIsWaitedFor()
    {
        QLockFile lock(trayLockPath());
        QVERIFY(claimTray(lock));
        QProcess second;
        start(second, {});
        QVERIFY(second.waitForStarted());
        QTest::qWait(500); // it may or may not have asked yet
        QCOMPARE(second.state(), QProcess::Running);
        int opened = 0;
        const auto channel = listenAsTray([&opened] { ++opened; });
        QVERIFY(channel);
        QTRY_COMPARE_WITH_TIMEOUT(second.state(), QProcess::NotRunning, 30000);
        QCOMPARE(second.exitCode(), 0);
        QCOMPARE(opened, 1);
    }

    // It gets the request, but goes away with it.
    void thePlaceOfAnEndingTrayIsTakenWithAWindow()
    {
        QLockFile lock(trayLockPath());
        QVERIFY(claimTray(lock));
        auto channel = std::make_unique<QLocalServer>();
        QVERIFY(channel->listen(trayChannelName()));
        QProcess second;
        start(second, {});
        QTRY_VERIFY_WITH_TIMEOUT(channel->hasPendingConnections(), 30000);
        channel.reset();
        lock.unlock();
        QByteArray log;
        QTRY_VERIFY2_WITH_TIMEOUT(showsAWindow(second, log), log.constData(), 30000);
        QCOMPARE(second.state(), QProcess::Running);
        QVERIFY(waitForTray());
        QVERIFY(!claimTray(lock));
        QTRY_VERIFY_WITH_TIMEOUT(isRegisteredNow(), 30000);
        stop(second);
    }

    // Whenever the second start comes, there is one tray in the end.
    void aTrayThatQuitsIsReplaced()
    {
        for (int round = 0; round < 5; ++round) {
            QProcess tray;
            start(tray, {});
            QVERIFY(waitForTray());
            QVERIFY(quit(tray));
            QTest::qSleep(round * 5);
            QProcess next;
            start(next, {});
            QVERIFY(tray.waitForFinished(30000));
            QCOMPARE(tray.exitStatus(), QProcess::NormalExit);
            QCOMPARE(tray.exitCode(), 0);
            QVERIFY(waitForTray());
            QCOMPARE(next.state(), QProcess::Running);
            QLockFile lock(trayLockPath());
            QVERIFY(!claimTray(lock));
            stop(next);
        }
    }

    // One becomes the tray, and the others reach it while it is still starting.
    void severalStartsAtOnceLeaveOneTray()
    {
        std::array<QProcess, 4> starts;
        for (QProcess &luch : starts)
            start(luch, {});
        const auto running = [&starts] {
            return std::count_if(starts.begin(), starts.end(), [](const QProcess &luch) {
                return luch.state() == QProcess::Running;
            });
        };
        QTRY_COMPARE_WITH_TIMEOUT(running(), 1, 30000);
        QByteArray log;
        for (QProcess &luch : starts) {
            if (luch.state() == QProcess::Running) {
                QTRY_VERIFY2_WITH_TIMEOUT(showsAWindow(luch, log), log.constData(), 30000);
                stop(luch);
            } else {
                QCOMPARE(luch.exitCode(), 0);
                QCOMPARE(luch.readAll().trimmed(), QByteArray("Luch is already running."));
            }
        }
    }

    void aTrayThatCrashedIsReplaced()
    {
        QProcess tray;
        start(tray, {});
        QVERIFY(waitForTray());
        stop(tray);
        QVERIFY(QFile::exists(trayLockPath()));
        QProcess next;
        start(next, {});
        QVERIFY(waitForTray());
        QCOMPARE(next.state(), QProcess::Running);
        stop(next);
    }
};

QTEST_GUILESS_MAIN(WindowsTrayTest)
#include "win-tray.moc"
