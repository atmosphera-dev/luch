#include <QDir>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

// The real picker, opened and dismissed with Escape.
class PickerExitTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theWindowGoesBeforeWhatItReads()
    {
        QTemporaryDir home{QDir::tempPath() + QStringLiteral("/pe-XXXXXX")};
        QVERIFY(home.isValid());
        auto env = QProcessEnvironment::systemEnvironment();
        for (const char *name : {"HOME", "CFFIXED_USER_HOME", "XDG_CONFIG_HOME",
                                 "XDG_CACHE_HOME", "XDG_RUNTIME_DIR"})
            env.insert(QString::fromLatin1(name), home.path());
        env.insert(QStringLiteral("USERPROFILE"), QDir::toNativeSeparators(home.path()));
        env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
                   QStringLiteral("unix:path=") + home.filePath(QStringLiteral("no-bus")));
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("QT_QUICK_BACKEND"), QStringLiteral("software"));
        env.insert(QStringLiteral("QT_FORCE_STDERR_LOGGING"), QStringLiteral("1"));
        env.remove(QStringLiteral("QT_LOGGING_RULES")); // could hide what is checked
        env.insert(QStringLiteral("QT_PLUGIN_PATH"), QStringLiteral(QT_PLUGINS_DIR));
        env.insert(QStringLiteral("QT_QPA_GENERIC_PLUGINS"), QStringLiteral("luch-escape-key"));

        QProcess luch;
        luch.setProcessEnvironment(env);
        luch.setProcessChannelMode(QProcess::MergedChannels);
        luch.start(QStringLiteral(LUCH_EXECUTABLE), {QStringLiteral("https://exit.test/")});
        const bool ended = luch.waitForFinished(30000);
        luch.kill();
        const QByteArray log = luch.readAll();
        QVERIFY2(ended, log.constData());
        QCOMPARE(luch.exitStatus(), QProcess::NormalExit);
        // A picker that cannot load ends with 1 too, but never gets the key.
        QVERIFY2(log.contains("escape-key: delivered"), log.constData());
        QCOMPARE(luch.exitCode(), 1); // dismissed, nothing opened
        // A binding that outlives its object reports the null it reads.
        QVERIFY2(!log.contains("TypeError"), log.constData());
    }
};

QTEST_GUILESS_MAIN(PickerExitTest)
#include "picker-exit.moc"
