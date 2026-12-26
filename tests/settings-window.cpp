#include <QDir>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

// `luch --settings` must open its window from the binary's own resources.
class SettingsWindowTest : public QObject
{
    Q_OBJECT

    static QProcessEnvironment isolatedEnvironment(const QString &configHome)
    {
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("XDG_CONFIG_HOME"), configHome);
        // macOS keeps configuration below the home directory instead.
        env.insert(QStringLiteral("HOME"), configHome);
        env.insert(QStringLiteral("CFFIXED_USER_HOME"), configHome);
        env.insert(QStringLiteral("USERPROFILE"), QDir::toNativeSeparators(configHome));
        // The software renderer needs no GPU and logs the same frame line.
        env.insert(QStringLiteral("QT_QUICK_BACKEND"), QStringLiteral("software"));
        env.insert(QStringLiteral("QT_LOGGING_RULES"),
                   QStringLiteral("qt.scenegraph.time.renderloop.debug=true"));
        // Without a terminal Qt may log to the journal instead of stderr.
        env.insert(QStringLiteral("QT_FORCE_STDERR_LOGGING"), QStringLiteral("1"));
        return env;
    }

private Q_SLOTS:
    void rendersFromPackagedResources()
    {
        QTemporaryDir config;
        QVERIFY(config.isValid());
        QProcess luch;
        luch.setProcessEnvironment(isolatedEnvironment(config.path()));
        luch.setProcessChannelMode(QProcess::MergedChannels);
        luch.start(QStringLiteral(LUCH_EXECUTABLE),
                   {QStringLiteral("--settings"), QStringLiteral("-platform"),
                    QStringLiteral("offscreen")});
        QVERIFY2(luch.waitForStarted(), qPrintable(luch.errorString()));

        QByteArray log;
        const auto rendered = [&] {
            log += luch.readAll();
            return log.contains("Frame rendered with");
        };
        QTRY_VERIFY_WITH_TIMEOUT(rendered() || luch.state() == QProcess::NotRunning, 30000);
        const bool showedWindow = rendered();
        const bool stayedOpen = luch.state() == QProcess::Running;
#ifdef Q_OS_WIN
        luch.kill(); // only a window on the screen can be asked to close
#else
        luch.terminate();
#endif
        if (luch.state() != QProcess::NotRunning && !luch.waitForFinished())
            luch.kill();
        luch.waitForFinished();
        QVERIFY2(showedWindow && stayedOpen, log.constData());
    }
};

QTEST_GUILESS_MAIN(SettingsWindowTest)
#include "settings-window.moc"
