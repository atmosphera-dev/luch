#include <QDirIterator>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

// Runs `luch --daemon` itself: on macOS a second one leaves, on Linux it stays.
class TrayProcessTest : public QObject
{
    Q_OBJECT

    static void start(QProcess &tray, const QString &home, const QString &config)
    {
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("HOME"), home);
        env.insert(QStringLiteral("CFFIXED_USER_HOME"), home);
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), home);
        env.insert(QStringLiteral("XDG_CONFIG_HOME"), config);
        tray.setProcessEnvironment(env);
        tray.start(QStringLiteral(LUCH_EXECUTABLE),
                   {QStringLiteral("--daemon"), QStringLiteral("-platform"),
                    QStringLiteral("offscreen")});
    }

    // A tray stores its settings file once it is the one that runs.
    static bool settingsStored(const QString &below)
    {
        return QDirIterator(below, {QStringLiteral("settings.json")}, QDir::Files,
                            QDirIterator::Subdirectories).hasNext();
    }

private Q_SLOTS:
    void secondTray()
    {
        QTemporaryDir home;
        QTemporaryDir otherConfig;
        QVERIFY(home.isValid() && otherConfig.isValid());
        QProcess first;
        start(first, home.path(), home.path());
        QTRY_VERIFY_WITH_TIMEOUT(settingsStored(home.path()), 30000);

        QProcess second;
        start(second, home.path(), otherConfig.path());
#ifdef Q_OS_MACOS
        QVERIFY(second.waitForFinished());
        QCOMPARE(second.exitStatus(), QProcess::NormalExit);
        QCOMPARE(second.exitCode(), 0);
        QCOMPARE(second.readAllStandardOutput(), QByteArray("Luch is already running.\n"));
#else
        QTRY_VERIFY_WITH_TIMEOUT(settingsStored(otherConfig.path()), 30000);
        QCOMPARE(second.state(), QProcess::Running);
        second.kill();
        QVERIFY(second.waitForFinished());
#endif
        QCOMPARE(first.state(), QProcess::Running);
        first.kill();
        QVERIFY(first.waitForFinished());
    }
};

QTEST_GUILESS_MAIN(TrayProcessTest)
#include "tray-process.moc"
