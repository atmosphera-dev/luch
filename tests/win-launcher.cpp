#include "emptyfocustoken.h"
#include "launcher_win.h"
#include "launchrequest.h"
#include "win-recorded-launch.h"

#include <QGuiApplication>
#include <QSignalSpy>
#include <QWindow>
#include <QtTest>

using namespace Luch;

class WindowsLauncherTest : public QObject
{
    Q_OBJECT

    RecordedLaunch m_folder;
    QString m_browser;

private Q_SLOTS:
    void initTestCase()
    {
        m_browser = m_folder.copyRecorder(
            QStringLiteral("Program Files (x86)/\u043b\u0443\u0447 & 100%/browser.exe"));
        QVERIFY(!m_browser.isEmpty());
        qputenv("LUCH_TEST_VARIABLE", "expanded");
    }

    // Whoever made the link chose its text. None of it may become an argument of
    // its own, for example one that loads an extension.
    void theLinkIsOneExactArgument_data()
    {
        QTest::addColumn<QString>("link");
        for (const char *link : {
                 "https://a.test/", "https://a.test/?a=1&b=2|c<d>e^f",
                 "https://a.test/\" --load-extension=C:\\x \"", "https://a.test/\"\"\"", "\"", "\"\"",
                 "https://a.test/a b  c", "https://a.test/a\tb", " https://a.test/ ",
                 "https://a.test/%LUCH_TEST_VARIABLE%?%20=%u%%", "https://a.test/^^!x!^&",
                 "https://a.test/\\", "https://a.test/\\\\", "https://a.test/a b\\",
                 "https://a.test/a b\\\\", "https://a.test/\\\"", "https://a.test/a b\\\\\"",
                 "https://a.test/\\\" \\\\\" x", "https://a.test/'a b'`c`$(d);e", "--version",
                 "https://a.test/*?.exe", "file:///C:/a%20b/c.html", "C:\\a b\\c.html"})
            QTest::addRow("%s", link) << QString::fromLatin1(link);
        QTest::newRow("other scripts")
            << QStringLiteral("https://a.test/\u043b\u0443\u0447 \u516c\u53f8/\u0627?\U0001f600=\u00e9");
        QTest::newRow("long") << QStringLiteral("https://a.test/?%1\\\" x")
                                     .arg(QString(10000, QLatin1Char('a')));
    }

    void theLinkIsOneExactArgument()
    {
        QFETCH(QString, link);
        WindowsLauncherBackend backend;
        QVERIFY(backend.isApplication(m_browser));
        Launcher launcher(backend);
        QSignalSpy launched(&launcher, &Launcher::launched);
        const auto check = [&](const QString &exec, const QStringList &expected) {
            launched.clear();
            QVERIFY(RecordedLaunch::open(launcher, link, exec));
            QTRY_COMPARE(launched.size(), 1);
            QTRY_VERIFY_WITH_TIMEOUT(m_folder.hasReport(), 30000);
            const RecordedLaunch::Report report = m_folder.takeReport();
            QCOMPARE(report.arguments, expected);
            QCOMPARE(report.windowsArguments, expected);
        };
        // As an installed browser, and as a command in config.json.
        check(m_browser, {link});
        if (QTest::currentTestFailed())
            return;
        check(QStringLiteral("\"%1\" --flag \"--link=%u\" %u --end").arg(m_browser),
              {QStringLiteral("--flag"), QStringLiteral("--link=") + link, link,
               QStringLiteral("--end")});
    }

    // Before it starts, and only if the user wants to follow the link.
    void theBrowserMayComeUp_data()
    {
        QTest::addColumn<bool>("follow");
        QTest::newRow("follow") << true;
        QTest::newRow("stay") << false;
    }

    void theBrowserMayComeUp()
    {
        QFETCH(bool, follow);
        QStringList events;
        WindowsLauncherBackend backend([&events] { events << QStringLiteral("allowed"); });
        EmptyFocusTokenRequester requester;
        QWindow window;
        Launcher launcher(backend);
        connect(&launcher, &Launcher::launched, this,
                [&events] { events << QStringLiteral("launched"); });
        if (follow)
            launcher.setActivationSource(&requester, &window);
        QVERIFY(RecordedLaunch::open(launcher, QStringLiteral("https://a.test/"), m_browser));
        QTRY_VERIFY_WITH_TIMEOUT(m_folder.hasReport(), 30000);
        m_folder.takeReport();
        QCOMPARE(events, follow ? QStringList({QStringLiteral("allowed"), QStringLiteral("launched")})
                                : QStringList{QStringLiteral("launched")});
    }

    // A program that is not started gets no permission either.
    void nothingComesUpForARefusedProgram()
    {
        int allowed = 0;
        WindowsLauncherBackend backend([&allowed] { ++allowed; });
        LaunchRequest request;
        request.activate = true;
        for (const char *program : {"C:\\x\\a.bat", "C:\\x\\missing.exe"}) {
            request.program = QString::fromLatin1(program);
            QStringList errors;
            backend.open(request, {}, [&errors](bool ok, const QString &error) {
                errors << (ok ? QString() : error);
            });
            QCOMPARE(errors.size(), 1);
            QVERIFY(!errors.first().isEmpty());
        }
        QCOMPARE(allowed, 0);
    }

    void aProgramThatDoesNotStartIsReported()
    {
        const QString broken = m_folder.nativePath(QStringLiteral("broken.exe"));
        QFile file(broken);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("not a program") > 0);
        file.close();
        WindowsLauncherBackend backend;
        Launcher launcher(backend);
        QSignalSpy failed(&launcher, &Launcher::launchFailed);
        QVERIFY(RecordedLaunch::open(launcher, QStringLiteral("https://a.test/"), broken));
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first().at(1).toString(), QStringLiteral("Failed to start ") + broken);
    }
};

QTEST_MAIN(WindowsLauncherTest)
#include "win-launcher.moc"
