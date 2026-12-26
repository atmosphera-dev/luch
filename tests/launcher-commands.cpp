#include "focustoken.h"
#include "launcher.h"
#include "launcherbackend.h"
#include "platform.h"
#include "transport.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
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

// Stands in for a browser: this program, started as `--browser <file> ...`, reports
// how it was started.
int runBrowser(const QStringList &arguments)
{
    QStringList report{QDir::currentPath(), qEnvironmentVariable("XDG_ACTIVATION_TOKEN"),
                       qEnvironmentVariable("QT_WAYLAND_SHELL_INTEGRATION")};
    report += arguments.sliced(3);
    // Under its final name only once it is complete.
    QFile file(arguments.at(2) + QStringLiteral(".part"));
    const QByteArray text = report.join(QLatin1Char('\n')).toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size())
        return 1;
    file.close();
    return file.rename(arguments.at(2)) ? 0 : 1;
}

// The platform's own backend, starting real commands.
class LauncherCommandsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void commandReceivesTheCapturedRequest()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString captured = dir.filePath(QStringLiteral("captured by the browser"));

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
            QStringLiteral("\"%1\" --browser \"%2\" --flag %u")
                .arg(QCoreApplication::applicationFilePath(), captured)));
        QVERIFY(QDir::setCurrent(QDir::rootPath()));
        QTRY_COMPARE(launched.size(), 1);
        QTRY_VERIFY(QFile::exists(captured));
        QFile result(captured);
        QVERIFY(result.open(QIODevice::ReadOnly));
#ifdef Q_OS_LINUX
        const QString token = QStringLiteral("the-token");
#else
        const QString token; // only Wayland has them
#endif
        QCOMPARE(QString::fromUtf8(result.readAll()).split(QLatin1Char('\n')),
                 (QStringList{intended, token, "original", "--flag", target.raw}));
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

int main(int argc, char *argv[])
{
    if (argc > 3 && qstrcmp(argv[1], "--browser") == 0) {
        QCoreApplication app(argc, argv);
        return runBrowser(app.arguments());
    }
    QGuiApplication app(argc, argv);
    LauncherCommandsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "launcher-commands.moc"
