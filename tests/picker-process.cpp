#include "pickerprocess.h"

#include <QTemporaryDir>
#include <QtTest>

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <sys/resource.h>
#include <unistd.h>

using namespace Luch;

namespace {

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
        usleep(10000);
}

// Stands in for a picker: `--report-claim <what> <directory>`.
int runPicker(const QString &what, const QDir &place)
{
    if (what == QStringLiteral("ends"))
        return 0;
    if (what == QStringLiteral("dies"))
        return raise(SIGKILL);
    createFile(place.filePath(QStringLiteral("pid")), QByteArray::number(getpid()));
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
    startPicker(app.applicationFilePath(), {QStringLiteral("claims"), place.path()}, [] {});
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &app, [&] {
        if (QFile::exists(place.filePath(QStringLiteral("pid"))))
            app.quit();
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

    pid_t pid() const
    {
        QFile file(path("pid"));
        return file.open(QIODevice::ReadOnly) ? file.readAll().toInt() : 0;
    }

    static bool isGone(pid_t pid) { return kill(pid, 0) != 0 && errno == ESRCH; }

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

    // The one that started it is gone, and nobody reads the report.
    void aPickerOutlivesTheTray()
    {
        QProcess tray;
        tray.start(QCoreApplication::applicationFilePath(),
                   {QStringLiteral("--tray"), m_place->path()});
        QVERIFY(tray.waitForFinished(30000));
        QCOMPARE(tray.exitStatus(), QProcess::NormalExit);
        QCOMPARE(tray.exitCode(), 0);
        QVERIFY(pid() > 0);
        QVERIFY(!isGone(pid()));
        // Signals for the terminal of the tray must not reach it.
        QVERIFY(getsid(pid()) != getsid(0));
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
