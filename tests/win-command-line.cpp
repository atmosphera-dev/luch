#include "commandline_win.h"
#include "registration_win.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

using namespace Luch;

Q_DECLARE_METATYPE(std::optional<QString>)

// Every link that Windows hands over comes this way, and whoever made the link
// chose its text.
class WindowsCommandLineTest : public QObject
{
    Q_OBJECT

    static void isolate(QProcess &luch, const QTemporaryDir &home)
    {
        const QString settings = home.filePath(QStringLiteral("AppData/Local/luch"));
        QVERIFY(QDir().mkpath(settings));
        QFile file(settings + QStringLiteral("/settings.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write(R"({"logPayload":true})") > 0);
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("USERPROFILE"), QDir::toNativeSeparators(home.path()));
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("QT_FORCE_STDERR_LOGGING"), QStringLiteral("1"));
        // In case one of the options does work.
        env.insert(QStringLiteral("LUCH_REGISTRY_KEY"), QStringLiteral("Software\\Luch-Tests"));
        luch.setProcessEnvironment(env);
        luch.setProgram(QStringLiteral(LUCH_EXECUTABLE));
    }

    // The link in the queue of the picker, or null while there is none.
    static QString queuedLink(const QByteArray &log)
    {
        const QByteArray mark("luch payload: ");
        const auto at = log.indexOf(mark);
        const auto end = log.indexOf('\n', at);
        if (at < 0 || end < 0)
            return {};
        return QJsonDocument::fromJson(log.sliced(at + mark.size(), end - at - mark.size()))
            .object().value(QStringLiteral("original")).toObject()
            .value(QStringLiteral("raw")).toString();
    }

private Q_SLOTS:
    void everythingBehindTheSwitchIsOneLink_data()
    {
        QTest::addColumn<QString>("behindTheProgram");
        QTest::addColumn<std::optional<QString>>("link");
        const auto is = [](const QString &link) { return std::optional<QString>(link); };
        const std::optional<QString> none;

        QTest::newRow("link") << " --single-argument https://a.test/" << is("https://a.test/");
        QTest::newRow("more options") << " --single-argument https://a.test/\" --set-default"
                                      << is("https://a.test/\" --set-default");
        QTest::newRow("quotes") << " --single-argument \"https://a.test/\" \"b\""
                                << is("\"https://a.test/\" \"b\"");
        QTest::newRow("only an option") << " --single-argument --set-default"
                                        << is("--set-default");
        QTest::newRow("the switch again") << " --single-argument --single-argument x"
                                          << is("--single-argument x");
        QTest::newRow("trailing backslash") << " --single-argument C:\\a b\\"
                                            << is("C:\\a b\\");
        QTest::newRow("backslash and quote") << " --single-argument a\\\" b"
                                             << is("a\\\" b");
        QTest::newRow("spaces") << " --single-argument  a  b "
                                << is(" a  b ");
        QTest::newRow("other scripts")
            << QStringLiteral(" --single-argument https://a.test/\u043b\u0443\u0447?\u516c=\U0001f600")
            << is(QStringLiteral("https://a.test/\u043b\u0443\u0447?\u516c=\U0001f600"));
        QTest::newRow("empty") << " --single-argument " << is("");
        QTest::newRow("nothing at all") << " --single-argument" << is("");
        QTest::newRow("tabs") << "\t \t--single-argument\ta\tb" << is("a\tb");

        QTest::newRow("no arguments") << "" << none;
        QTest::newRow("blanks only") << "  " << none;
        QTest::newRow("plain link") << " https://a.test/" << none;
        QTest::newRow("longer option") << " --single-arguments a" << none;
        QTest::newRow("with a value") << " --single-argument=a" << none;
        QTest::newRow("behind another argument") << " a --single-argument b" << none;
    }

    void everythingBehindTheSwitchIsOneLink()
    {
        QFETCH(QString, behindTheProgram);
        QFETCH(std::optional<QString>, link);
        for (const char *program : {"luch.exe", "\"C:\\Program Files\\Luch\\luch.exe\"",
                                    "C:\\\"Program Files\"\\luch.exe",
                                    "\"C:\\a --single-argument b\\luch.exe\"",
                                    " \t\"C:\\a b\\luch.exe\""})
            QCOMPARE(singleArgument(QString::fromLatin1(program) + behindTheProgram), link);
    }

    void theRegisteredCommandBringsTheLinkBack()
    {
        const QString command =
            commandForLinks(QStringLiteral("C:/Program Files/Luch --set-default/luch.exe"));
        QVERIFY(command.startsWith(
            QStringLiteral("\"C:\\Program Files\\Luch --set-default\\luch.exe\" ")));
        const QString link = QStringLiteral("https://a.test/\" --daemon %1 \\");
        QCOMPARE(command.count(QStringLiteral("%1")), 1);
        QCOMPARE(singleArgument(QString(command).replace(QStringLiteral("%1"), link)),
                 std::optional<QString>(link));
        QCOMPARE(singleArgument(QString(command).remove(QStringLiteral("%1"))),
                 std::optional<QString>(QString()));
    }

    // The real program: the options in the link do nothing, and it stays whole.
    void aLinkCannotAddOptions_data()
    {
        QTest::addColumn<QString>("link");
        QTest::newRow("Luch") << "https://a.test/\" --set-default --unregister --version --settings";
        QTest::newRow("Qt") << "https://a.test/\" -platform nonsense -platformpluginpath C:\\x";
        QTest::newRow("other scripts")
            << QStringLiteral("https://a.test/\u043b\u0443\u0447 \u516c\u53f8");
    }

    void aLinkCannotAddOptions()
    {
        QFETCH(QString, link);
        const QTemporaryDir home;
        QProcess luch;
        isolate(luch, home);
        luch.setNativeArguments(kSingleArgument.toString() + QLatin1Char(' ') + link);
        luch.start();
        QByteArray log;
        QTRY_VERIFY_WITH_TIMEOUT((log += luch.readAllStandardError(), !queuedLink(log).isNull())
                                     || luch.state() == QProcess::NotRunning, 30000);
        QVERIFY2(luch.state() == QProcess::Running, log.constData());
        QCOMPARE(queuedLink(log), link);
        QCOMPARE(luch.readAllStandardOutput(), QByteArray());
        luch.kill();
        QVERIFY(luch.waitForFinished());
    }

    void anOptionInPlaceOfALinkIsRefused_data()
    {
        QTest::addColumn<QString>("link");
        for (const char *option : {"--version", "--set-default", "--unregister", "--daemon", ""})
            QTest::addRow("'%s'", option) << QString::fromLatin1(option);
    }

    void anOptionInPlaceOfALinkIsRefused()
    {
        QFETCH(QString, link);
        const QTemporaryDir home;
        QProcess luch;
        isolate(luch, home);
        luch.setNativeArguments(kSingleArgument.toString() + QLatin1Char(' ') + link);
        luch.start();
        QVERIFY(luch.waitForFinished(30000));
        QCOMPARE(luch.exitCode(), 2);
        QCOMPARE(luch.readAllStandardOutput(), QByteArray());
        QVERIFY(luch.readAllStandardError().contains("not a routable"));
    }

    // Arguments outside of the system's old code page.
    void aFileWithAnyNameIsInspected()
    {
        const QTemporaryDir home;
        QProcess luch;
        isolate(luch, home);
        const QString path = home.filePath(QStringLiteral("\u043b\u0443\u0447 \u516c.html"));
        QFile page(path);
        QVERIFY(page.open(QIODevice::WriteOnly));
        QVERIFY(page.write("<!doctype html><html></html>") > 0);
        page.close();
        luch.setArguments({QStringLiteral("--inspect"), path});
        luch.start();
        QVERIFY(luch.waitForFinished(30000));
        const QJsonObject original =
            QJsonDocument::fromJson(luch.readAllStandardOutput()).object()
                .value(QStringLiteral("payload")).toObject()
                .value(QStringLiteral("original")).toObject();
        QCOMPARE(original.value(QStringLiteral("raw")).toString(), path);
        QCOMPARE(original.value(QStringLiteral("kind")).toString(), QStringLiteral("htmlfile"));
    }
};

QTEST_GUILESS_MAIN(WindowsCommandLineTest)
#include "win-command-line.moc"
