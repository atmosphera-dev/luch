#include "linkorder_win.h"
#include "platform.h"

#include <QCoreApplication>
#include <QProcess>
#include <QtTest>

#include <cstdio>
#include <iostream>
#include <string>

using namespace Luch;

namespace {

void say(const char *word)
{
    std::printf("%s\n", word);
    std::fflush(stdout);
}

// Stands in for the process of a link. Each line it reads lets it go one step.
int runLink(int limitMs)
{
    say("started");
    std::string line;
    std::getline(std::cin, line);
    say(awaitEarlierStarts(limitMs) ? "its turn" : "gave up");
    std::getline(std::cin, line);
    Platform::leaveLinkOrder();
    say("left");
    std::getline(std::cin, line);
    return 0;
}

class LinkProcess : public QProcess
{
public:
    explicit LinkProcess(const QString &limitMs = QStringLiteral("60000"))
    {
        start(QCoreApplication::applicationFilePath(), {QStringLiteral("--link"), limitMs});
    }
    ~LinkProcess() override
    {
        kill();
        waitForFinished();
    }
    void step() { write("\n"); }
    bool says(const QByteArray &word)
    {
        return QTest::qWaitFor([this] { return canReadLine(); }, 60000)
            && readLine().trimmed() == word;
    }
};

} // namespace

class WindowsLinkOrderTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theTimeDecidesAndThenTheNumber()
    {
        QVERIFY(startedBefore({9, 1}, {2, 5}));
        QVERIFY(!startedBefore({2, 5}, {9, 1}));
        QVERIFY(startedBefore({2, 5}, {9, 5}));
        QVERIFY(!startedBefore({2, 5}, {2, 5}));
    }

    // The later ones are ready first here.
    void aLaterLinkWaitsForTheEarlierOnes()
    {
        LinkProcess first;
        QVERIFY(first.says("started"));
        LinkProcess second;
        QVERIFY(second.says("started"));
        LinkProcess third;
        QVERIFY(third.says("started"));
        third.step();
        second.step();
        QTest::qWait(500); // a wrong turn would come now
        QVERIFY(!third.canReadLine());
        QVERIFY(!second.canReadLine());

        first.step();
        QVERIFY(first.says("its turn"));
        QVERIFY(!second.canReadLine());
        first.step();
        QVERIFY(first.says("left"));
        QVERIFY(second.says("its turn"));
        QVERIFY(!third.canReadLine());
        second.step();
        QVERIFY(second.says("left"));
        QVERIFY(third.says("its turn"));
    }

    // The last one waits the shortest for the one that hangs, and still comes last.
    void oneThatHangsDoesNotChangeTheOrderOfTheOthers()
    {
        LinkProcess hangs;
        QVERIFY(hangs.says("started"));
        LinkProcess second(QStringLiteral("60000"));
        QVERIFY(second.says("started"));
        LinkProcess third(QStringLiteral("5000"));
        QVERIFY(third.says("started"));
        second.step();
        third.step();
        QVERIFY(second.says("its turn"));
        QVERIFY(!third.canReadLine());
        second.step();
        QVERIFY(second.says("left"));
        QVERIFY(third.says("gave up")); // on the first one
    }

    void oneThatEndsIsNotWaitedFor()
    {
        LinkProcess first;
        QVERIFY(first.says("started"));
        LinkProcess second;
        QVERIFY(second.says("started"));
        second.step();
        first.kill();
        QVERIFY(second.says("its turn"));
    }

    void oneThatHangsIsNotWaitedForForever()
    {
        LinkProcess earlier;
        QVERIFY(earlier.says("started"));
        QProcess later;
        later.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--impatient")});
        QVERIFY(later.waitForFinished(60000));
        QCOMPARE(later.readAll().trimmed(), QByteArray("gave up"));
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList arguments = app.arguments();
    if (arguments.contains(QStringLiteral("--link")))
        return runLink(arguments.last().toInt());
    if (arguments.contains(QStringLiteral("--impatient"))) {
        say(awaitEarlierStarts(100) ? "its turn" : "gave up");
        return 0;
    }
    Platform::leaveLinkOrder(); // the test itself has the same program
    WindowsLinkOrderTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "win-link-order.moc"
