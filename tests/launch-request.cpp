#include "launchrequest.h"

#include <QtTest>

using namespace Luch;

class LaunchRequestTest : public QObject
{
    Q_OBJECT

    static Target urlTarget()
    {
        Target target;
        target.raw = target.urlForm = QStringLiteral("https://original.example/");
        return target;
    }

    static Target fileTarget()
    {
        Target target;
        target.kind = Target::HtmlFile;
        target.raw = QStringLiteral("relative.html");
        target.path = QStringLiteral("/sender/file space.html");
        target.urlForm = QStringLiteral("file:///sender/file%20space.html");
        return target;
    }

private Q_SLOTS:
    void selectsWhatIsPresented()
    {
        const QString variant = QStringLiteral("https://variant.example/");
        QCOMPARE(selectedTargetUrl(urlTarget(), variant), variant);
        QCOMPARE(selectedTargetUrl(urlTarget(), {}), urlTarget().raw);
        QCOMPARE(selectedTargetUrl(fileTarget(), {}), fileTarget().urlForm);
        Target withoutUrl = fileTarget();
        withoutUrl.urlForm.clear();
        QCOMPARE(selectedTargetUrl(withoutUrl, {}), withoutUrl.raw);
    }

    void expandsFieldCodes_data()
    {
        QTest::addColumn<bool>("file");
        QTest::addColumn<QString>("token");
        QTest::addColumn<QString>("expected");
        const QString url = QStringLiteral("https://x.example/a%20b");
        QTest::newRow("u") << false << "%u" << url;
        QTest::newRow("U") << false << "%U" << url;
        QTest::newRow("embedded") << false << "--app=%u" << QString("--app=" + url);
        QTest::newRow("f for a url") << false << "%f" << "";
        QTest::newRow("f") << true << "%f" << "/sender/file space.html";
        QTest::newRow("F") << true << "%F" << "/sender/file space.html";
        QTest::newRow("percent") << false << "%%" << "%";
        QTest::newRow("percent then u") << false << "%%u" << "%u";
        QTest::newRow("ignored") << false << "%i%c%k%d%D%n%N%v%m" << "";
        QTest::newRow("unknown") << false << "%x" << "%x";
        QTest::newRow("trailing") << false << "a%" << "a%";
        QTest::newRow("plain") << false << "--new-window" << "--new-window";
    }

    void expandsFieldCodes()
    {
        QFETCH(bool, file);
        QFETCH(QString, token);
        QFETCH(QString, expected);
        QCOMPARE(expandFieldCodes(token, file ? fileTarget() : urlTarget(),
                                  QStringLiteral("https://x.example/a%20b")),
                 expected);
    }

    void capturesTheWholeIntent()
    {
        LaunchIntent intent;
        intent.serial = 9;
        intent.targetIdentity = 42;
        intent.target = fileTarget();
        intent.presentedUrl = QStringLiteral("https://variant.example/");
        intent.execLine = QStringLiteral("browser --class \"two words\" %i %u %f");
        intent.desktopId = QStringLiteral("org.example.Browser");
        intent.dbusActivatable = true;
        intent.workingDirectory = QStringLiteral("/sender");
        intent.environment.insert(QStringLiteral("KEY"), QStringLiteral("before"));
        const auto request = buildLaunchRequest(intent);
        intent.environment.insert(QStringLiteral("KEY"), QStringLiteral("after"));

        QVERIFY(request.has_value());
        QCOMPARE(request->serial, quint64(9));
        QCOMPARE(request->targetIdentity, quint64(42));
        QCOMPARE(request->selectedUrl, QStringLiteral("https://variant.example/"));
        QCOMPARE(request->program, QStringLiteral("browser"));
        // %i expands to nothing, so it must not leave an empty argument.
        QCOMPARE(request->arguments,
                 (QStringList{QStringLiteral("--class"), QStringLiteral("two words"),
                              QStringLiteral("https://variant.example/"),
                              QStringLiteral("/sender/file space.html")}));
        QCOMPARE(request->workingDirectory, QStringLiteral("/sender"));
        QCOMPARE(request->environment.value(QStringLiteral("KEY")),
                 QStringLiteral("before"));
        QCOMPARE(request->desktopId, QStringLiteral("org.example.Browser"));
        QVERIFY(request->dbusActivatable);
    }

    void reportsWhyThereIsNoCommand()
    {
        LaunchIntent intent;
        intent.target = urlTarget();
        QString error;
        QVERIFY(!buildLaunchRequest(intent, &error));
        QCOMPARE(error, QStringLiteral("Empty Exec line"));
        intent.execLine = QStringLiteral("%i");
        QVERIFY(!buildLaunchRequest(intent, &error));
        QCOMPARE(error, QStringLiteral("Exec line has no program"));
        QVERIFY(!buildLaunchRequest(intent)); // the message is optional
    }

    void applicationPathIsNotACommandLine()
    {
        LaunchIntent intent;
        intent.target = urlTarget();
        intent.execLine = QStringLiteral("/Applications/My \"Browser\" %u.app");
        intent.application = true;
        intent.activate = true;
        const auto request = buildLaunchRequest(intent);
        QVERIFY(request);
        QCOMPARE(request->program, intent.execLine);
        QCOMPARE(request->arguments, QStringList{urlTarget().raw});
        QVERIFY(request->application);
        QVERIFY(request->activate);
    }
};

QTEST_GUILESS_MAIN(LaunchRequestTest)
#include "launch-request.moc"
