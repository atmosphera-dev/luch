#include "pickerprocess.h"

#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <cstdio>

#ifdef Q_OS_WIN
#    include <qt_windows.h>
#else
#    include <cerrno>
#    include <csignal>
#    include <sys/resource.h>
#    include <unistd.h>
#endif

using namespace Luch;

namespace {

// Ends this process without any cleanup.
int crash()
{
#ifdef Q_OS_WIN
    return TerminateProcess(GetCurrentProcess(), 1);
#else
    return raise(SIGKILL);
#endif
}

bool isGone(qint64 pid)
{
#ifdef Q_OS_WIN
    const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, DWORD(pid));
    if (!process)
        return true;
    const bool ended = WaitForSingleObject(process, 0) == WAIT_OBJECT_0;
    CloseHandle(process);
    return ended;
#else
    return kill(pid_t(pid), 0) != 0 && errno == ESRCH;
#endif
}

// What Ctrl+C or the end of a terminal reaches: a session, or on Windows a
// console. This process says whether it is in one with pid.
bool sharesTerminalWith(qint64 pid)
{
#ifdef Q_OS_WIN
    DWORD processes[64];
    const DWORD count = GetConsoleProcessList(processes, 64);
    return std::find(processes, processes + qMin<DWORD>(count, 64), DWORD(pid))
        != processes + qMin<DWORD>(count, 64);
#else
    return getsid(pid_t(pid)) == getsid(0);
#endif
}

void createFile(const QString &path, const QByteArray &content = {})
{
    // Under its final name only once it is complete.
    QFile file(path + QStringLiteral(".new"));
    if (file.open(QIODevice::WriteOnly) && file.write(content) == content.size()) {
        file.close();
        file.rename(path);
    }
}

void waitForFile(const QString &path)
{
    for (int i = 0; i < 3000 && !QFile::exists(path); ++i)
        QThread::msleep(10);
}

// Stands in for a picker: `--report-claim <what> <directory>`.
int runPicker(const QString &what, const QDir &place)
{
    if (what == QStringLiteral("ends"))
        return 0;
    if (what == QStringLiteral("dies"))
        return crash();
    createFile(place.filePath(QStringLiteral("pid")), QByteArray::number(QCoreApplication::applicationPid()));
    waitForFile(place.filePath(QStringLiteral("claim")));
    reportClaim();
    puts("more output");
    fflush(stdout);
    createFile(place.filePath(QStringLiteral("claimed")));
    waitForFile(place.filePath(QStringLiteral("end")));
    return 0;
}

// Stands in for the tray, which quits while its picker is starting.
int runTray(QCoreApplication &app, const QDir &place)
{
#ifdef Q_OS_WIN
    // One with a window, as if started from a prompt: programs share that one.
    FreeConsole();
    AllocConsole();
#endif
    startPicker(app.applicationFilePath(), {QStringLiteral("claims"), place.path()}, [] {});
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &app, [&] {
        QFile pid(place.filePath(QStringLiteral("pid")));
        if (!pid.open(QIODevice::ReadOnly))
            return;
        // A picker that shares our terminal ends with it.
        app.exit(sharesTerminalWith(pid.readAll().toLongLong()) ? 1 : 0);
    });
    poll.start(10);
    return app.exec();
}

} // namespace

class PickerProcessTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_place;
    int m_settled = 0;

    QString path(const char *name) const { return m_place->filePath(QLatin1String(name)); }

    void start(const char *what)
    {
        startPicker(QCoreApplication::applicationFilePath(),
                    {QLatin1String(what), m_place->path()}, [this] { ++m_settled; });
    }

    qint64 pid() const
    {
        QFile file(path("pid"));
        return file.open(QIODevice::ReadOnly) ? file.readAll().toLongLong() : 0;
    }

private Q_SLOTS:
    void init()
    {
        m_place = std::make_unique<QTemporaryDir>();
        QVERIFY(m_place->isValid());
        m_settled = 0;
    }

    void theClaimSettlesARunningPicker()
    {
        start("claims");
        QTRY_VERIFY_WITH_TIMEOUT(pid() > 0, 30000);
        QCOMPARE(m_settled, 0);
        createFile(path("claim"));
        QTRY_COMPARE_WITH_TIMEOUT(m_settled, 1, 30000);
        QVERIFY(!isGone(pid()));
        createFile(path("end"));
        QTRY_VERIFY_WITH_TIMEOUT(isGone(pid()), 30000);
        QCoreApplication::processEvents();
        QCOMPARE(m_settled, 1); // its end does not count again
    }

    void aPickerThatEndsWithoutAReportIsSettled_data()
    {
        QTest::addColumn<QByteArray>("what");
        QTest::newRow("exit") << QByteArray("ends");
        QTest::newRow("crash") << QByteArray("dies");
    }

    void aPickerThatEndsWithoutAReportIsSettled()
    {
        QFETCH(QByteArray, what);
        start(what.constData());
        QTRY_COMPARE_WITH_TIMEOUT(m_settled, 1, 30000);
    }

    void aPickerThatDoesNotStartIsSettled()
    {
        QTest::ignoreMessage(QtWarningMsg,
                             QRegularExpression(QStringLiteral("could not start the picker")));
        startPicker(path("missing"), {}, [this] { ++m_settled; });
        QTRY_COMPARE_WITH_TIMEOUT(m_settled, 1, 30000);
    }

#ifndef Q_OS_WIN // it has no such limit that a process could run into
    void aPickerWithoutFreeFileDescriptorsIsSettled_data()
    {
        QTest::addColumn<int>("spare");
        // Each number lets the start get a little further before it fails.
        for (int spare = 0; spare <= 6; ++spare)
            QTest::addRow("%d free", spare) << spare;
    }

    void aPickerWithoutFreeFileDescriptorsIsSettled()
    {
        QFETCH(int, spare);
        rlimit before;
        QCOMPARE(getrlimit(RLIMIT_NOFILE, &before), 0);
        const int next = dup(STDIN_FILENO); // the lowest free number
        QVERIFY(next >= 0);
        ::close(next);
        rlimit tight = before;
        tight.rlim_cur = rlim_t(next + spare);
        QCOMPARE(setrlimit(RLIMIT_NOFILE, &tight), 0);
        start("ends");
        QCOMPARE(setrlimit(RLIMIT_NOFILE, &before), 0);
        QTRY_COMPARE_WITH_TIMEOUT(m_settled, 1, 30000);
    }
#endif

    // The one that started it is gone, and nobody reads the report.
    void aPickerOutlivesTheTray()
    {
        QProcess tray;
        tray.start(QCoreApplication::applicationFilePath(),
                   {QStringLiteral("--tray"), m_place->path()});
        QVERIFY(tray.waitForFinished(30000));
        QCOMPARE(tray.exitStatus(), QProcess::NormalExit);
        QCOMPARE(tray.exitCode(), 0); // 1 if they share a terminal
        QVERIFY(pid() > 0);
        QVERIFY(!isGone(pid()));
        createFile(path("claim"));
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(path("claimed")), 30000);
        createFile(path("end"));
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList arguments = app.arguments();
    if (arguments.size() == 4
        && arguments.at(1) == QStringLiteral("--") + reportClaimOption())
        return runPicker(arguments.at(2), QDir(arguments.at(3)));
    if (arguments.size() == 3 && arguments.at(1) == QStringLiteral("--tray"))
        return runTray(app, QDir(arguments.at(2)));
    PickerProcessTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "picker-process.moc"
