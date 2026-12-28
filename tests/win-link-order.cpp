#include "linkorder_win.h"
#include "platform.h"
#include "useridentity_win.h"

#include <QCoreApplication>
#include <QProcess>
#include <QScopeGuard>
#include <QtTest>

#include <qt_windows.h>

#include <aclapi.h>
#include <sddl.h>

#include <cstdio>
#include <iostream>
#include <string>

using namespace Luch;

namespace {

constexpr int kAnyLeadMs = 3600000;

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
    say(awaitEarlierStarts(limitMs, kAnyLeadMs) ? "its turn" : "gave up");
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

    void aStartThatHadItsTimeIsNotAwaited()
    {
        const ProcessStart later{7, 100'000'000};
        QVERIFY(isAwaited({3, 100'000'000}, later, 0));
        QVERIFY(isAwaited({3, 80'000'000}, later, 2000));
        QVERIFY(!isAwaited({3, 79'999'999}, later, 2000));
        QVERIFY(isAwaited({3, 0}, later, kAnyLeadMs));
    }

    // An administrator's Luch may have made the mark of one that is not.
    void theMarkBelongsToTheUser()
    {
        const std::wstring name = QStringLiteral("Local\\luch-left-link-order-%1")
                                      .arg(QCoreApplication::applicationPid()).toStdWString();
        const HANDLE mark = OpenEventW(READ_CONTROL | SYNCHRONIZE, FALSE, name.c_str());
        QVERIFY(mark);
        const auto close = qScopeGuard([mark] { CloseHandle(mark); });
        QCOMPARE(WaitForSingleObject(mark, 0), DWORD(WAIT_OBJECT_0));
        PACL allowed = nullptr;
        PSECURITY_DESCRIPTOR security = nullptr;
        QCOMPARE(GetSecurityInfo(mark, SE_KERNEL_OBJECT, DACL_SECURITY_INFORMATION, nullptr,
                                 nullptr, &allowed, nullptr, &security),
                 DWORD(ERROR_SUCCESS));
        const auto release = qScopeGuard([security] { LocalFree(security); });
        QCOMPARE(int(allowed->AceCount), 1);
        void *entry = nullptr;
        QVERIFY(GetAce(allowed, 0, &entry));
        LPWSTR sid = nullptr;
        QVERIFY(ConvertSidToStringSidW(&static_cast<ACCESS_ALLOWED_ACE *>(entry)->SidStart, &sid));
        QCOMPARE(QString::fromWCharArray(sid), ownUser());
        LocalFree(sid);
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

    void oneThatHangsDelaysOnlyTheNextLink()
    {
        LinkProcess hangs;
        QVERIFY(hangs.says("started"));
        hangs.step();
        QVERIFY(hangs.says("its turn")); // and never leaves
        for (const char *answer : {"gave up", "its turn"}) {
            LinkProcess later(QStringLiteral("1000"));
            QVERIFY(later.says("started"));
            later.step();
            QVERIFY(later.says(answer));
        }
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
        say(awaitEarlierStarts(100, kAnyLeadMs) ? "its turn" : "gave up");
        return 0;
    }
    Platform::leaveLinkOrder(); // the test itself has the same program
    WindowsLinkOrderTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "win-link-order.moc"
