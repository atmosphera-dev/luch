#include "platform.h"
#include "program_win.h"
#include "win-recorded-launch.h"

#include <QGuiApplication>
#include <QProcess>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QtTest>

using namespace Luch;

// Windows gives batch files to cmd.exe, which reads a link again and runs what is
// behind an "&" in it.
class WindowsProgramTest : public QObject
{
    Q_OBJECT

    // Also the current folder: a batch file and a link in cmd.exe both write there.
    RecordedLaunch m_folder;
    const QString m_link = QStringLiteral("https://a.test/?a=1&echo.>injected.txt&b=2");
    QString m_previousFolder;

    bool nothingRan() const
    {
        return !QFile::exists(m_folder.nativePath(QStringLiteral("ran.txt")))
            && !QFile::exists(m_folder.nativePath(QStringLiteral("injected.txt")));
    }

    void forgetWhatRan() const
    {
        QFile::remove(m_folder.nativePath(QStringLiteral("ran.txt")));
        QFile::remove(m_folder.nativePath(QStringLiteral("injected.txt")));
    }

    void writeBatchFile(const QString &relative)
    {
        QFile file(m_folder.nativePath(relative));
        QVERIFY(QDir().mkpath(QFileInfo(file.fileName()).path()));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write("@echo ran>ran.txt\r\n") > 0);
    }

private Q_SLOTS:
    void initTestCase()
    {
        m_previousFolder = QDir::currentPath();
        QVERIFY(QDir::setCurrent(m_folder.nativePath(QStringLiteral("."))));
        writeBatchFile(QStringLiteral("a.bat"));
        writeBatchFile(QStringLiteral("b.cmd"));
        writeBatchFile(QStringLiteral("two words/c.bat"));
        writeBatchFile(QStringLiteral("in path/d.cmd"));
        writeBatchFile(QStringLiteral("in path/both.bat"));
        QVERIFY(!m_folder.copyRecorder(QStringLiteral("in path/both.exe")).isEmpty());
        QVERIFY(!m_folder.copyRecorder(QStringLiteral("in path/real.exe")).isEmpty());
        qputenv("PATH", m_folder.nativePath(QStringLiteral("in path")).toLocal8Bit() + ';'
                            + qgetenv("PATH"));
    }

    void cleanupTestCase() { QVERIFY(QDir::setCurrent(m_previousFolder)); }

    void batchFilesAreRecognized_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<bool>("isBatch");
        for (const char *path : {"C:\\x\\a.bat", "C:\\x\\a.cmd", "C:\\x\\a.BaT", "a.CMD",
                                 "C:/x/a.bat", "C:\\x\\a.bat.", "C:\\x\\a.bat ",
                                 "C:\\x\\a.bat . .", "C:\\x\\a.exe.bat", "C:\\x\\.bat",
                                 "C:\\x\\a.bat::$DATA", "C:\\x\\a.bat .:b", "C:\\x\\a.txt:b.bat",
                                 "\\\\?\\C:\\x\\a.bat", "\\\\host\\x\\a.cmd", "C:a.bat",
                                 "C:\\x\\a.bat\\", "C:\\x\\LONGNA~1.BAT"})
            QTest::addRow("%s", path) << path << true;
        for (const char *path : {"C:\\x\\a.exe", "C:\\x.bat\\a.exe", "C:\\x.cmd/a.exe",
                                 "C:\\x\\bat", "C:\\x\\a.bat.exe", "C:\\x\\a.batch", ""})
            QTest::addRow("not %s", path) << path << false;
    }

    void batchFilesAreRecognized()
    {
        QFETCH(QString, path);
        QFETCH(bool, isBatch);
        QCOMPARE(isBatchFile(path), isBatch);
        QCOMPARE(reasonToRefuse(path).isEmpty(), !isBatch);
    }

    void theCommandInterpreterIsRefusedToo()
    {
        QVERIFY(!reasonToRefuse(QStringLiteral("C:\\Windows\\System32\\cmd.exe")).isEmpty());
        QVERIFY(!reasonToRefuse(QStringLiteral("C:\\Windows\\SysWOW64\\CMD.EXE")).isEmpty());
        QVERIFY(!reasonToRefuse(QStringLiteral("C:\\x\\cmd.exe::$DATA")).isEmpty());
        QVERIFY(!reasonToRefuse(QStringLiteral("cmd.exe .")).isEmpty());
        QVERIFY(reasonToRefuse(QStringLiteral("C:\\x\\notcmd.exe")).isEmpty());
        QVERIFY(reasonToRefuse(QStringLiteral("C:\\cmd.exe\\a.exe")).isEmpty());
    }

    void programsAreFoundLikeAtAPrompt()
    {
        const auto inPath = [this](const char *name) {
            return m_folder.nativePath(QStringLiteral("in path/") + QLatin1String(name));
        };
        QCOMPARE(findProgram(QStringLiteral("real")), inPath("real.exe"));
        QCOMPARE(findProgram(QStringLiteral("real.exe")), inPath("real.exe"));
        QCOMPARE(findProgram(QStringLiteral("\"real\"")), inPath("real.exe"));
        QCOMPARE(findProgram(QStringLiteral("both")), inPath("both.exe"));
        QCOMPARE(findProgram(QStringLiteral("d")), inPath("d.cmd"));
        QCOMPARE(findProgram(inPath("real")), inPath("real.exe"));
        QCOMPARE(findProgram(inPath("real.exe . ")), inPath("real.exe"));
        QCOMPARE(findProgram(QDir::fromNativeSeparators(inPath("x/../real.exe"))),
                 inPath("real.exe"));

        QCOMPARE(findProgram(QString()), QString());
        QCOMPARE(findProgram(QStringLiteral(" ")), QString());
        QCOMPARE(findProgram(QStringLiteral("luch-test-no-such-program")), QString());
        QCOMPARE(findProgram(m_folder.nativePath(QStringLiteral("in path"))), QString());
        QCOMPARE(findProgram(inPath("d.cmd") + QChar::Null + QStringLiteral(".exe")), QString());
    }

    // It is the folder of whatever opened the link, so anyone may have put
    // a "firefox.exe" there.
    void theCurrentFolderIsNotSearched()
    {
        const QString previous = QDir::currentPath();
        const auto restore = qScopeGuard([&] { QDir::setCurrent(previous); });
        QVERIFY(!m_folder.copyRecorder(QStringLiteral("downloads/planted.exe")).isEmpty());
        QVERIFY(QDir::setCurrent(m_folder.nativePath(QStringLiteral("downloads"))));
        QCOMPARE(findProgram(QStringLiteral("planted")), QString());
        QCOMPARE(findProgram(QStringLiteral("planted.exe")), QString());
    }

    void onlyAnExistingExeFileIsAProgram()
    {
        const QString program = m_folder.nativePath(QStringLiteral("in path/real.exe"));
        QVERIFY(isProgram(program));
        QVERIFY(isProgram(QDir::fromNativeSeparators(program)));
        QVERIFY(!isProgram(QLatin1Char('"') + program + QLatin1Char('"')));
        QVERIFY(!isProgram(program + QStringLiteral(" --flag")));
        QVERIFY(!isProgram(QStringLiteral("real.exe")));
        QVERIFY(!isProgram(m_folder.nativePath(QStringLiteral("a.bat"))));
        QVERIFY(!isProgram(m_folder.nativePath(QStringLiteral("missing.exe"))));
        QVERIFY(QDir().mkpath(m_folder.nativePath(QStringLiteral("folder.exe"))));
        QVERIFY(!isProgram(m_folder.nativePath(QStringLiteral("folder.exe"))));
    }

    // The reason for all of this. If Windows ever stops doing it, look again.
    void aLinkRunsCommandsInABatchFile()
    {
        QProcess process;
        process.start(m_folder.nativePath(QStringLiteral("a.bat")), {m_link});
        QVERIFY(process.waitForFinished());
        QVERIFY(QFile::exists(m_folder.nativePath(QStringLiteral("ran.txt"))));
        QVERIFY(QFile::exists(m_folder.nativePath(QStringLiteral("injected.txt"))));
        forgetWhatRan();
    }

    // What is in config.json, with @ in place of the folder.
    void disguisedBatchFilesDoNotRun_data()
    {
        QTest::addColumn<QString>("command");
        for (const char *command : {
                 "@\\a.bat %u", "@\\b.cmd %u", "@/a.bat %u", "@\\A.BAT %u", "@\\a.bat",
                 "\"@\\two words\\c.bat\" %u", "\"\"\"\"@\\two words\\c.bat\"\"\"\" %u",
                 "\"\"\"@\\a.bat\"\"\" %u", "@\\\"a\".b\"at\" %u",
                 "@\\a.bat. %u", "@\\a.bat... %u", "\"@\\a.bat \" %u", "\"@\\a.bat . .\" %u",
                 "@\\a %u", "@\\b %u", "@\\x\\..\\a.bat %u", "@\\a.bat::$DATA %u",
                 "\\\\?\\@\\a.bat %u", "\\\\.\\@\\a.bat %u", "d %u", "d.cmd %u", "D.CMD. %u",
                 "\"d.cmd \" %u", "both.bat %u", "cmd /c @\\a.bat %u", "cmd.exe /c d %u",
                 "\"cmd.exe \" /c @\\a.bat %u", "cmd.exe::$DATA /c d %u", "%COMSPEC%"})
            QTest::addRow("%s", command) << QString::fromLatin1(command);
    }

    void disguisedBatchFilesDoNotRun()
    {
        QFETCH(QString, command);
        command.replace(QLatin1Char('@'), m_folder.nativePath(QStringLiteral(".")).chopped(2));
        if (command == QStringLiteral("%COMSPEC%"))
            command = QStringLiteral("\"%1\" /c %u").arg(qEnvironmentVariable("COMSPEC"));

        // Not needed for the answer, but shows which of them Windows would run.
        QStringList direct = QProcess::splitCommand(command);
        direct.replaceInStrings(QStringLiteral("%u"), m_link);
        QProcess process;
        process.start(direct.takeFirst(), direct);
        process.closeWriteChannel();
        process.waitForFinished();
        qInfo().noquote() << (nothingRan() ? "Windows does not run" : "Windows runs") << command;
        process.kill();
        process.waitForFinished();
        forgetWhatRan();

        const auto backend = Platform::createLauncherBackend();
        QVERIFY(!backend->isApplication(command));
        Launcher launcher(*backend);
        QSignalSpy launched(&launcher, &Launcher::launched);
        QSignalSpy failed(&launcher, &Launcher::launchFailed);
        QVERIFY(RecordedLaunch::open(launcher, m_link, command));
        QTRY_COMPARE(launched.size() + failed.size(), 1);
        QCOMPARE(launched.size(), 0);
        QVERIFY2(failed.first().at(1).toString().contains(QStringLiteral("cmd.exe")),
                 qPrintable(failed.first().at(1).toString()));
        QVERIFY(nothingRan());
    }
};

QTEST_MAIN(WindowsProgramTest)
#include "win-program.moc"
