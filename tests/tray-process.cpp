#include <QDir>
#include <QDirIterator>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

#ifdef Q_OS_WIN
#    include "win-registry.h"
#endif

// Runs `luch --daemon` itself: on Linux a second one stays, elsewhere it leaves.
class TrayProcessTest : public QObject
{
    Q_OBJECT

    static void start(QProcess &tray, const QString &home, const QString &config)
    {
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("HOME"), home);
        env.insert(QStringLiteral("CFFIXED_USER_HOME"), home);
        env.insert(QStringLiteral("USERPROFILE"), QDir::toNativeSeparators(home));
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
#ifdef Q_OS_WIN
        const TestRegistry registry; // a tray registers itself
#endif
        QTemporaryDir home;
        QTemporaryDir otherConfig;
        QVERIFY(home.isValid() && otherConfig.isValid());
        QProcess first;
        start(first, home.path(), home.path());
        QTRY_VERIFY_WITH_TIMEOUT(settingsStored(home.path()), 30000);

        QProcess second;
        start(second, home.path(), otherConfig.path());
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
        QVERIFY(second.waitForFinished());
        QCOMPARE(second.exitStatus(), QProcess::NormalExit);
        QCOMPARE(second.exitCode(), 0);
        QCOMPARE(second.readAllStandardOutput().trimmed(),
                 QByteArray("Luch is already running."));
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
