#include "focustoken.h"
#include "launcher.h"
#include "launcherbackend.h"
#include "platform.h"
#include "transport.h"

#include <QDir>
#include <QFile>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QWindow>
#include <QtTest>

using namespace Luch;

namespace {

class GivenToken : public FocusTokenRequester
{
public:
    void requestToken(quint64 serial, QWindow *, const QString &) override
    {
        Q_EMIT tokenReady(serial, QStringLiteral("the-token"));
    }
    void cancel() override {}
};

} // namespace

// The platform's own backend, starting real commands.
class LauncherCommandsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // A script reports what it was started with.
    void commandReceivesTheCapturedRequest()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString captured = dir.filePath(QStringLiteral("captured"));
        QFile script(dir.filePath(QStringLiteral("browser")));
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("printf '%s\\n' \"$PWD\" \"$XDG_ACTIVATION_TOKEN\""
                     " \"$QT_WAYLAND_SHELL_INTEGRATION\" \"$@\" > \"$0.part\"\n"
                     "mv \"$0.part\" \"${0%/*}/captured\"\n");
        script.close();

        const QString previousDirectory = QDir::currentPath();
        const auto restore = qScopeGuard([&] { QDir::setCurrent(previousDirectory); });
        // The picker's own start changes this on Linux; children get it back.
        qputenv("QT_WAYLAND_SHELL_INTEGRATION", "original");
        Platform::preAppInit();
        const auto backend = Platform::createLauncherBackend();
        GivenToken activation;
        QWindow window;
        Launcher launcher(*backend);
        launcher.setActivationSource(&activation, &window);
        Target target;
        target.raw = QStringLiteral("https://a.example/?q=%20&x=1");
        launcher.setTarget(target, 1);
        QSignalSpy launched(&launcher, &Launcher::launched);
        QVERIFY(QDir::setCurrent(dir.path()));
        const QString intended = QDir::currentPath();
        QVERIFY(launcher.launch(
            QStringLiteral("sh \"%1\" --flag %u").arg(script.fileName())));
        QVERIFY(QDir::setCurrent(QDir::rootPath()));
        QTRY_COMPARE(launched.size(), 1);
        QTRY_VERIFY(QFile::exists(captured));
        QFile result(captured);
        QVERIFY(result.open(QIODevice::ReadOnly));
#ifdef Q_OS_MACOS
        const QString token; // macOS has none
#else
        const QString token = QStringLiteral("the-token");
#endif
        QCOMPARE(QString::fromUtf8(result.readAll()).split(QLatin1Char('\n')),
                 (QStringList{intended, token, "original", "--flag", target.raw, ""}));
    }

    void missingProgramIsReported()
    {
        const auto backend = Platform::createLauncherBackend();
        Launcher launcher(*backend);
        Target target;
        target.raw = QStringLiteral("a");
        launcher.setTarget(target, 5);
        QSignalSpy failed(&launcher, &Launcher::launchFailed);
        QVERIFY(launcher.launch(QStringLiteral("/nonexistent/browser %u")));
        QCOMPARE(failed.size(), 1);
        QCOMPARE(failed.first().at(0).toULongLong(), 5ull);
        QCOMPARE(failed.first().at(1).toString(),
                 QStringLiteral("Failed to start /nonexistent/browser"));
    }
};

QTEST_MAIN(LauncherCommandsTest)
#include "launcher-commands.moc"
