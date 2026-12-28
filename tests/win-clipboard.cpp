#include "launcher.h"
#include "launcher_win.h"
#include "launchrequest.h"
#include "transport.h"

#include <QGuiApplication>
#include <QProcess>
#include <QScopeGuard>
#include <QtTest>

#include <qt_windows.h>

#include <thread>

using namespace Luch;

namespace {

// Asks Windows itself, not Qt, which would know its own text anyway.
QString clipboardText()
{
    if (!OpenClipboard(nullptr))
        return {};
    const auto close = qScopeGuard([] { CloseClipboard(); });
    const HANDLE data = GetClipboardData(CF_UNICODETEXT);
    const auto *text = data ? static_cast<const wchar_t *>(GlobalLock(data)) : nullptr;
    if (!text)
        return {};
    const auto unlock = qScopeGuard([data] { GlobalUnlock(data); });
    return QString::fromWCharArray(text);
}

// As the clipboard history of Windows: has the clipboard open before this returns,
// and closes it when it has the text, which the thread of the caller has to give.
void askForText()
{
    const HANDLE opened = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::thread([opened] {
        while (!OpenClipboard(nullptr))
            Sleep(1);
        SetEvent(opened);
        GetClipboardData(CF_UNICODETEXT);
        CloseClipboard();
    }).detach();
    WaitForSingleObject(opened, INFINITE);
}

// Another program that has the clipboard open and does nothing.
void holdClipboard(DWORD forMs)
{
    const HANDLE opened = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::thread([opened, forMs] {
        while (!OpenClipboard(nullptr))
            Sleep(1);
        SetEvent(opened);
        Sleep(forMs);
        CloseClipboard();
    }).detach();
    WaitForSingleObject(opened, INFINITE);
}

// The history asks as soon as the clipboard has changed.
class AskedBackend final : public LauncherBackend
{
public:
    void open(const LaunchRequest &, const QString &, Done) override {}
    bool persistClipboard(const QString &text) override
    {
        askForText();
        return m_backend.persistClipboard(text);
    }

private:
    WindowsLauncherBackend m_backend;
};

// Returns 0 if the picker would keep its link and say why.
int runBlockedCopy(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    WindowsLauncherBackend backend;
    Launcher launcher(backend);
    Target target;
    launcher.setTarget(target, 1);
    QSignalSpy copied(&launcher, &Launcher::copied);
    QSignalSpy failed(&launcher, &Launcher::launchFailed);
    holdClipboard(INFINITE);
    launcher.copyToClipboard(QStringLiteral("https://blocked.test/"));
    const bool kept = copied.isEmpty() && failed.size() == 1;
    TerminateProcess(GetCurrentProcess(), kept ? 0 : 3);
    return 3;
}

// The other process: copies like the picker and then ends, or is ended.
int runCopy(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    const QString end = app.arguments().at(2);
    WindowsLauncherBackend backend;
    AskedBackend askedBackend;
    const bool asked = end == QStringLiteral("asked");
    Launcher launcher(asked ? static_cast<LauncherBackend &>(askedBackend) : backend);
    if (end == QStringLiteral("busy"))
        holdClipboard(700); // Qt alone gives up after 300 ms
    launcher.copyToClipboard(app.arguments().at(3));
    if (end != QStringLiteral("ends"))
        TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}

} // namespace

class WindowsClipboardTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theTextOutlivesLuch_data()
    {
        QTest::addColumn<QString>("end");
        QTest::newRow("ends") << "ends";
        QTest::newRow("killed") << "killed"; // so Qt has no chance to help
        QTest::newRow("asked for the text, then killed") << "asked";
        QTest::newRow("busy clipboard, then killed") << "busy";
    }

    void theTextOutlivesLuch()
    {
        QFETCH(QString, end);
        const QString text =
            QStringLiteral("https://a.test/%1?a=1&b=\u043b\u0443\u0447 \U0001f600").arg(end);
        QVERIFY(clipboardText() != text);
        QProcess luch;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("windows"));
        luch.setProcessEnvironment(environment);
        luch.setProcessChannelMode(QProcess::ForwardedChannels);
        luch.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--copy"), end, text});
        QVERIFY(luch.waitForFinished());
        QCOMPARE(luch.exitCode(), 0);
        QTRY_COMPARE(clipboardText(), text); // another program may be using it
    }

    void aCopyThatFailsIsReported()
    {
        QProcess luch;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("windows"));
        luch.setProcessEnvironment(environment);
        luch.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--blocked-copy")});
        QVERIFY(luch.waitForFinished());
        QCOMPARE(luch.exitCode(), 0);
    }
};

int main(int argc, char *argv[])
{
    if (argc == 4 && qstrcmp(argv[1], "--copy") == 0)
        return runCopy(argc, argv);
    if (argc == 2 && qstrcmp(argv[1], "--blocked-copy") == 0)
        return runBlockedCopy(argc, argv);
    QCoreApplication app(argc, argv);
    WindowsClipboardTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "win-clipboard.moc"
