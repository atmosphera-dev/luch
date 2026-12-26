#include "launcher.h"
#include "launcher_win.h"
#include "transport.h"

#include <QGuiApplication>
#include <QProcess>
#include <QScopeGuard>
#include <QtTest>

#include <qt_windows.h>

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

// The other process: copies like the picker and then ends, or is ended.
int runCopy(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    WindowsLauncherBackend backend;
    Launcher launcher(backend);
    launcher.copyToClipboard(app.arguments().at(3));
    if (app.arguments().at(2) == QStringLiteral("killed"))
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
};

int main(int argc, char *argv[])
{
    if (argc == 4 && qstrcmp(argv[1], "--copy") == 0)
        return runCopy(argc, argv);
    QCoreApplication app(argc, argv);
    WindowsClipboardTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "win-clipboard.moc"
