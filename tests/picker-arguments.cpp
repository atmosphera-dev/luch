#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

// `luch <target>...` puts every target into one picker, in order. The real
// binary runs without a desktop and logs each link as it enters the queue.
class PickerArgumentsTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_home{QDir::tempPath() + QStringLiteral("/pa-XXXXXX")};
    QByteArray m_log;

    void start(QProcess &luch, const QStringList &arguments,
               QProcess::ProcessChannelMode channels = QProcess::MergedChannels)
    {
        const QString home = m_home.path();
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("HOME"), home);
        env.insert(QStringLiteral("CFFIXED_USER_HOME"), home);
        env.insert(QStringLiteral("USERPROFILE"), QDir::toNativeSeparators(home));
        env.insert(QStringLiteral("XDG_CONFIG_HOME"), home + QStringLiteral("/Library/Preferences"));
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), home);
        env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
                   QStringLiteral("unix:path=") + home + QStringLiteral("/no-bus"));
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("QT_QUICK_BACKEND"), QStringLiteral("software"));
        env.insert(QStringLiteral("QT_FORCE_STDERR_LOGGING"), QStringLiteral("1"));
        luch.setProcessEnvironment(env);
        luch.setProcessChannelMode(channels);
        luch.start(QStringLiteral(LUCH_EXECUTABLE), arguments);
    }

    // The links this process has queued so far.
    QStringList queued(QProcess &luch)
    {
        static const QByteArray mark("luch payload: ");
        m_log += luch.readAll();
        QStringList urls;
        for (const QByteArray &line : m_log.split('\n')) {
            const auto at = line.indexOf(mark);
            const auto payload = at < 0
                ? QJsonDocument()
                : QJsonDocument::fromJson(line.sliced(at + mark.size()));
            if (payload.isObject())
                urls << payload.object().value(QStringLiteral("url")).toString();
        }
        return urls;
    }

    static QStringList links(const QString &host)
    {
        QStringList urls;
        for (int i = 1; i <= 3; ++i)
            urls << QStringLiteral("https://%1.test/%2").arg(host).arg(i);
        return urls;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        const QDir home(m_home.path());
        QVERIFY(home.mkpath(QStringLiteral("Library/Application Support")));
        for (const QString &directory : {QStringLiteral("Library/Preferences/luch"),
                                         QStringLiteral("AppData/Local/luch")}) {
            QVERIFY(home.mkpath(directory));
            QFile settings(home.filePath(directory + QStringLiteral("/settings.json")));
            QVERIFY(settings.open(QIODevice::WriteOnly));
            QVERIFY(settings.write(R"({"logPayload":true})") > 0);
        }
    }

    void everyTargetEntersOnePickerInOrder()
    {
        const QStringList first = links(QStringLiteral("first"));
        QStringList arguments = first;
        arguments.insert(1, QStringLiteral("nonsense://refused"));
        QProcess picker;
        start(picker, arguments);
        QTRY_VERIFY_WITH_TIMEOUT(queued(picker).size() >= 3
                                     || picker.state() == QProcess::NotRunning, 30000);
        QCOMPARE(queued(picker), first);

        // A second start hands its links over and ends.
        const QStringList second = links(QStringLiteral("second"));
        QProcess sender;
        start(sender, second);
        QVERIFY(sender.waitForFinished(30000));
        QCOMPARE(sender.exitCode(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(queued(picker).size(), 6, 30000);
        QCOMPARE(queued(picker), first + second);
        QCOMPARE(picker.state(), QProcess::Running);
        picker.kill();
        QVERIFY(picker.waitForFinished());
    }

    // One line, once the queue has an owner; nothing for anybody who did not ask.
    void theClaimIsReportedOnRequest()
    {
        const QString option = QStringLiteral("--report-claim");
        const QByteArray report("claim settled\n");
        const auto link = [](int i) { return QStringLiteral("https://report.test/%1").arg(i); };
        QProcess picker;
        start(picker, {option, link(1)}, QProcess::SeparateChannels);
        QTRY_COMPARE_WITH_TIMEOUT(picker.bytesAvailable(), report.size(), 30000);
        QCOMPARE(picker.readAllStandardOutput(), report);
        QCOMPARE(picker.state(), QProcess::Running);

        QProcess sender;
        start(sender, {option, link(2), link(3)}, QProcess::SeparateChannels);
        QVERIFY(sender.waitForFinished(30000));
        QCOMPARE(sender.exitCode(), 0);
        QCOMPARE(sender.readAllStandardOutput(), report);

        QProcess plain;
        start(plain, {link(4)}, QProcess::SeparateChannels);
        QVERIFY(plain.waitForFinished(30000));
        QCOMPARE(plain.exitCode(), 0);
        QCOMPARE(plain.readAllStandardOutput(), QByteArray());

        picker.kill();
        QVERIFY(picker.waitForFinished());
        QCOMPARE(picker.readAllStandardOutput(), QByteArray());
    }

    void theReportIsNotInTheHelp()
    {
        QProcess luch;
        start(luch, {QStringLiteral("--help")});
        QVERIFY(luch.waitForFinished(30000));
        const QByteArray help = luch.readAll();
        QVERIFY(help.contains("--set-default"));
        QVERIFY(!help.contains("report"));
    }

    // Elsewhere the package or the system takes the registration back.
    void onlyWindowsHasUnregister()
    {
#ifndef Q_OS_WIN
        QProcess luch;
        start(luch, {QStringLiteral("--unregister")});
        QVERIFY(luch.waitForFinished(30000));
        QCOMPARE(luch.exitCode(), 1);
        QVERIFY(luch.readAll().contains("unregister"));

        QProcess help;
        start(help, {QStringLiteral("--help")});
        QVERIFY(help.waitForFinished(30000));
        QVERIFY(!help.readAll().contains("unregister"));
#endif
    }

    void onlyRefusedTargetsEndWithAnError()
    {
        QProcess luch;
        start(luch, {QStringLiteral("nonsense://a"), QStringLiteral("nonsense://b")});
        QVERIFY(luch.waitForFinished(30000));
        QCOMPARE(luch.exitCode(), 2);
        const QByteArray log = luch.readAll();
        QVERIFY2(log.count("luch:") == 2, log.constData());
    }
};

QTEST_GUILESS_MAIN(PickerArgumentsTest)
#include "picker-arguments.moc"
