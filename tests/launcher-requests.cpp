#include "launcher.h"
#include "pickersession.h"
#include "queue.h"
#include "xdgactivation.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QWindow>
#include <QtTest>

#include <memory>
#include <utility>

using namespace Luch;

class FakeActivation : public XdgActivationTokenRequester
{
public:
    QList<quint64> requested;
    int cancellations = 0;
    bool failsAtOnce = false;

    void requestToken(quint64 serial, QWindow *, const QString &) override
    {
        requested.append(serial);
        if (failsAtOnce)
            Q_EMIT failed(serial);
    }
    void cancel() override { ++cancellations; }
    void complete(quint64 serial, const char *token)
    {
        Q_EMIT tokenReady(serial, QString::fromLatin1(token));
    }
    void completeLast(const char *token) { complete(requested.last(), token); }
};

class RecordingLauncher : public Launcher
{
public:
    struct Delivery {
        LaunchRequest request;
        QString token;
    };
    QList<Delivery> transports;
    QList<Delivery> commands;
    DeliveryCallback held; // every reply is held until answer()
    bool transportAccepts = true;
    bool commandStarts = true;

    void answer()
    {
        const auto done = std::exchange(held, nullptr);
        QVERIFY(done);
        done(transportAccepts); // may delete us
    }

protected:
    void tryTransports(const LaunchRequest &request, const QString &token,
                       DeliveryCallback done) override
    {
        QVERIFY(!held); // one at a time
        transports.append({request, token});
        held = std::move(done);
    }
    bool startCli(const LaunchRequest &request, const QString &token) override
    {
        commands.append({request, token});
        return commandStarts;
    }
};

// The queue, launcher and session wired as main.cpp wires them. The picker is
// reduced to whether the session wants it shown.
struct Picker
{
    TargetQueue queue;
    FakeActivation activation;
    QWindow window;
    RecordingLauncher launcher;
    PickerSession session{&queue, &launcher};
    QStringList log;

    explicit Picker(const QStringList &urls)
    {
        launcher.setActivationSource(&activation, &window);
        QObject::connect(&queue, &TargetQueue::currentChanged, &launcher, [this] {
            if (const Target *target = queue.current())
                launcher.setTarget(*target, queue.currentId());
            else
                launcher.clearTarget();
        });
        QObject::connect(&session, &PickerSession::showRequested, &launcher, [this] {
            log << QStringLiteral("show %1").arg(queue.currentRaw());
        });
        QObject::connect(&session, &PickerSession::hideRequested, &launcher,
                         [this] { log << QStringLiteral("hide"); });
        QObject::connect(&session, &PickerSession::finished, &launcher, [this](int code) {
            log << QStringLiteral("finished %1").arg(code);
        });
        for (const QString &url : urls)
            forward(url);
        session.start();
    }

    void forward(const QString &url)
    {
        Target target;
        target.raw = target.urlForm = url;
        queue.append(queue.reserveIdentity(), target, {});
    }

    bool launch(const char *exec = "browser %u")
    {
        launcher.setPresentedUrl(queue.currentRaw());
        return launcher.launch(QString::fromLatin1(exec));
    }

    // The token arrives, then the running browser's reply.
    void complete(const char *token)
    {
        activation.completeLast(token);
        launcher.answer();
    }

    // Runs the launcher's deferred step after a reported result.
    static void step() { QCoreApplication::processEvents(); }
};

class LauncherRequestsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void laterChoicesCannotChangeAnAcceptedLaunch()
    {
        Picker picker({"a", "b"});
        picker.launcher.setShellIntegrationRestore(true, QStringLiteral("original"));
        picker.launcher.setPresentedUrl(QStringLiteral("a-selected"));
        QVERIFY(picker.launcher.launch(QStringLiteral("browser --private %u"),
                                       QStringLiteral("org.example.Browser"), true));
        picker.launcher.setPresentedUrl(QStringLiteral("a-later"));
        picker.launcher.setShellIntegrationRestore(false, {});
        picker.queue.moveCursor(1);
        picker.activation.completeLast("token");

        QCOMPARE(picker.launcher.transports.size(), 1);
        const auto delivery = picker.launcher.transports.first();
        QCOMPARE(delivery.token, QStringLiteral("token"));
        QCOMPARE(delivery.request.selectedUrl, QStringLiteral("a-selected"));
        QCOMPARE(delivery.request.program, QStringLiteral("browser"));
        QCOMPARE(delivery.request.arguments,
                 (QStringList{QStringLiteral("--private"), QStringLiteral("a-selected")}));
        QCOMPARE(delivery.request.workingDirectory, QDir::currentPath());
        QCOMPARE(delivery.request.environment.value(
                     QStringLiteral("QT_WAYLAND_SHELL_INTEGRATION")),
                 QStringLiteral("original"));
        QCOMPARE(delivery.request.desktopId, QStringLiteral("org.example.Browser"));
        QVERIFY(delivery.request.dbusActivatable);
        QVERIFY(picker.launcher.commands.isEmpty());
    }

    void launchesRunInOrderAndRemoveOnlyTheirOwnTarget()
    {
        Picker picker({"a", "b"});
        QSignalSpy launched(&picker.launcher, &Launcher::launched);
        QVERIFY(picker.launch());
        picker.queue.moveCursor(1);
        QVERIFY(picker.launch());
        QCOMPARE(picker.activation.requested.size(), 1); // one at a time

        const quint64 first = picker.activation.requested.first();
        picker.activation.complete(first, "token-a");
        QCOMPARE(launched.size(), 0);
        picker.launcher.answer();
        QCOMPARE(launched.size(), 1);
        QCOMPARE(launched.first().first().toULongLong(), 1ull);
        QCOMPARE(picker.queue.currentRaw(), QStringLiteral("b"));
        QCOMPARE(picker.activation.requested.size(), 1);

        Picker::step();
        QCOMPARE(picker.activation.requested.size(), 2);
        picker.activation.complete(first, "stale");
        QCOMPARE(picker.launcher.transports.size(), 1);
        picker.activation.completeLast("token-b");
        QCOMPARE(picker.launcher.transports.last().request.selectedUrl, QStringLiteral("b"));
        QCOMPARE(picker.launcher.transports.last().token, QStringLiteral("token-b"));
        picker.launcher.answer();
        Picker::step();
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "finished 0"}));
    }

    void repeatIsIgnoredUntilTheFirstOneFails()
    {
        Picker picker({"a"});
        picker.launcher.transportAccepts = false;
        picker.launcher.commandStarts = false;
        QSignalSpy failed(&picker.launcher, &Launcher::launchFailed);
        QVERIFY(picker.launch("first %u"));
        QVERIFY(!picker.launch("second %u"));
        picker.complete("token");
        QCOMPARE(failed.size(), 1);
        QCOMPARE(failed.first().at(0).toULongLong(), 1ull);
        QCOMPARE(failed.first().at(1).toString(), QStringLiteral("Failed to start first"));
        Picker::step();
        QCOMPARE(picker.launcher.commands.size(), 1);
        QVERIFY(!picker.launcher.isBusy());
        QCOMPARE(picker.log, QStringList{"show a"}); // still there for a retry

        picker.launcher.commandStarts = true;
        QVERIFY(picker.launch("second %u"));
        picker.complete("token");
        Picker::step();
        QCOMPARE(picker.launcher.commands.size(), 2);
        QCOMPARE(picker.launcher.commands.last().request.program, QStringLiteral("second"));
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "finished 0"}));
    }

    void unusableCommandFailsForItsTarget()
    {
        Picker picker({"a"});
        QSignalSpy failed(&picker.launcher, &Launcher::launchFailed);
        QVERIFY(!picker.launch(""));
        QCOMPARE(failed.size(), 1);
        QCOMPARE(failed.first().at(0).toULongLong(), 1ull);
        QCOMPARE(failed.first().at(1).toString(), QStringLiteral("Empty Exec line"));
        QVERIFY(!picker.launcher.isBusy());
        QVERIFY(picker.launch());
    }

    void declinedTransportStartsTheSameCommand()
    {
        Picker picker({"a"});
        picker.launcher.transportAccepts = false;
        QVERIFY(picker.launch());
        picker.complete("token");
        QCOMPARE(picker.launcher.transports.size(), 1);
        QCOMPARE(picker.launcher.commands.size(), 1);
        QCOMPARE(picker.launcher.commands.first().request.serial,
                 picker.launcher.transports.first().request.serial);
        QCOMPARE(picker.launcher.commands.first().token, QStringLiteral("token"));
    }

    void requestsWhileAReplyIsHeldWaitTheirTurn()
    {
        Picker picker({"a", "b"});
        QVERIFY(picker.launch());
        picker.activation.completeLast("a");
        QVERIFY(!picker.launch()); // a is still outstanding
        picker.queue.moveCursor(1);
        QVERIFY(picker.launch());
        Picker::step();
        QCOMPARE(picker.activation.requested.size(), 1);
        QCOMPARE(picker.launcher.transports.size(), 1);

        picker.launcher.answer();
        Picker::step();
        QCOMPARE(picker.activation.requested.size(), 2);
        picker.complete("b");
        QCOMPARE(picker.launcher.transports.size(), 2);
        QCOMPARE(picker.launcher.transports.at(0).request.selectedUrl, QStringLiteral("a"));
        QCOMPARE(picker.launcher.transports.at(1).request.selectedUrl, QStringLiteral("b"));
        QVERIFY(picker.launcher.commands.isEmpty());
    }

    void onlyTheActiveRequestsReplyCounts()
    {
        Picker picker({"a", "b"});
        QSignalSpy launched(&picker.launcher, &Launcher::launched);
        QVERIFY(picker.launch());
        picker.queue.moveCursor(1);
        QVERIFY(picker.launch());
        picker.activation.completeLast("a");
        const DeliveryCallback replyToA = picker.launcher.held;
        picker.launcher.answer();
        replyToA(false); // nothing is active yet
        Picker::step();
        replyToA(false); // b waits for its token
        picker.activation.completeLast("b");
        replyToA(false); // b waits for its reply
        QCOMPARE(launched.size(), 1);
        QVERIFY(picker.launcher.commands.isEmpty());

        const DeliveryCallback replyToB = picker.launcher.held;
        picker.launcher.answer();
        Picker::step();
        replyToB(false);
        QCOMPARE(launched.size(), 2);
        QVERIFY(picker.launcher.commands.isEmpty());
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "finished 0"}));
    }

    void withoutAnActivationSourceOnlyTheCommandRuns()
    {
        Picker picker({"a"});
        picker.launcher.setActivationSource(nullptr, nullptr);
        QVERIFY(picker.launch());
        QVERIFY(picker.activation.requested.isEmpty());
        QVERIFY(picker.launcher.transports.isEmpty());
        QCOMPARE(picker.launcher.commands.size(), 1);
        QVERIFY(picker.launcher.commands.first().token.isEmpty());
        Picker::step();
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "finished 0"}));
    }

    void lostTokenStillLaunchesOnce_data()
    {
        QTest::addColumn<QString>("loss");
        for (const char *loss : {"refused", "timeout", "requester deleted",
                                 "window deleted", "source replaced"})
            QTest::newRow(loss) << QString::fromLatin1(loss);
    }

    void lostTokenStillLaunchesOnce()
    {
        QFETCH(QString, loss);
        auto activation = std::make_unique<FakeActivation>();
        auto window = std::make_unique<QWindow>();
        RecordingLauncher launcher;
        launcher.setActivationSource(activation.get(), window.get());
        Target target;
        target.raw = QStringLiteral("a");
        launcher.setTarget(target, 1);
        QSignalSpy idle(&launcher, &Launcher::idle);
        activation->failsAtOnce = loss == QLatin1String("refused");
        QVERIFY(launcher.launch(QStringLiteral("browser %u")));
        const quint64 serial = activation->requested.first();

        if (loss == QLatin1String("timeout")) {
            auto *timer = launcher.findChild<QTimer *>();
            QVERIFY(timer && timer->isActive());
            QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
            QCOMPARE(activation->cancellations, 1);
        } else if (loss == QLatin1String("requester deleted")) {
            activation.reset();
        } else if (loss == QLatin1String("window deleted")) {
            window.reset();
            QCOMPARE(activation->cancellations, 1);
        } else if (loss == QLatin1String("source replaced")) {
            launcher.setActivationSource(nullptr, nullptr);
            QCOMPARE(activation->cancellations, 1);
        }
        QCOMPARE(launcher.transports.size(), 1);
        QVERIFY(launcher.transports.first().token.isEmpty());
        launcher.answer();
        if (activation)
            activation->complete(serial, "late");
        QCoreApplication::processEvents();
        QCOMPARE(launcher.transports.size(), 1);
        QCOMPARE(idle.size(), 1);
    }

    void deletingTheLauncherRetiresItsToken()
    {
        FakeActivation activation;
        QWindow window;
        auto launcher = std::make_unique<RecordingLauncher>();
        launcher->setActivationSource(&activation, &window);
        launcher->setTarget(Target(), 1);
        QVERIFY(launcher->launch(QStringLiteral("browser")));
        launcher.reset();
        QCOMPARE(activation.cancellations, 1);
        activation.completeLast("late");
    }

    void aReplyAfterTheLauncherIsGoneIsIgnored()
    {
        FakeActivation activation;
        QWindow window;
        auto launcher = std::make_unique<RecordingLauncher>();
        launcher->setActivationSource(&activation, &window);
        launcher->setTarget(Target(), 1);
        QVERIFY(launcher->launch(QStringLiteral("browser")));
        activation.completeLast("token");
        const DeliveryCallback late = std::exchange(launcher->held, nullptr);
        QVERIFY(late);
        launcher.reset();
        late(false);
    }

    void declineComesLaterAndOnlyWhileItsTransportLives()
    {
        int declines = 0;
        const auto count = [&declines](bool accepted) { declines += accepted ? 100 : 1; };
        auto transport = std::make_unique<QObject>();
        declineLater(transport.get(), count);
        QCOMPARE(declines, 0);
        QCoreApplication::processEvents();
        QCOMPARE(declines, 1);
        declineLater(transport.get(), count);
        transport.reset();
        QCoreApplication::processEvents();
        QCOMPARE(declines, 1);
    }

    void receiverMayDeleteTheLauncher()
    {
        FakeActivation activation;
        QWindow window;
        auto *launcher = new RecordingLauncher;
        launcher->setActivationSource(&activation, &window);
        launcher->setTarget(Target(), 1);
        bool deleted = false;
        connect(launcher, &Launcher::launched, this, [&] {
            delete launcher;
            deleted = true;
        });
        QVERIFY(launcher->launch(QStringLiteral("browser")));
        activation.completeLast("token");
        launcher->answer();
        QVERIFY(deleted);
        QCoreApplication::processEvents();
    }

    void dismissalDrainsAcceptedLaunches_data()
    {
        QTest::addColumn<bool>("starts");
        QTest::newRow("launched") << true;
        QTest::newRow("failed") << false;
    }

    void dismissalDrainsAcceptedLaunches()
    {
        QFETCH(bool, starts);
        Picker picker({"a", "b", "never launched"});
        picker.launcher.transportAccepts = false;
        picker.launcher.commandStarts = starts;
        QVERIFY(picker.launch());
        picker.queue.moveCursor(1);
        QVERIFY(picker.launch());
        picker.session.dismiss();
        picker.session.dismiss();
        QCOMPARE(picker.log, (QStringList{"show a", "hide"}));

        picker.complete("a");
        Picker::step();
        QCOMPARE(picker.log, (QStringList{"show a", "hide"})); // b is outstanding
        picker.complete("b");
        QCOMPARE(picker.log.size(), 2); // the result is reported before the end
        Picker::step();
        QCOMPARE(picker.launcher.commands.size(), 2);
        QCOMPARE(picker.log, (QStringList{"show a", "hide",
                                          starts ? "finished 0" : "finished 1"}));
        picker.session.dismiss();
        QCOMPARE(picker.log.size(), 3);
    }

    void dismissalWhileAReplyIsHeldWaitsForIt()
    {
        Picker picker({"a"});
        QVERIFY(picker.launch());
        picker.activation.completeLast("token");
        picker.session.dismiss();
        Picker::step();
        QCOMPARE(picker.log, (QStringList{"show a", "hide"}));
        picker.launcher.answer();
        Picker::step();
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "finished 0"}));
    }

    void dismissalWithoutALaunchFinishesUnhandled()
    {
        Picker picker({"a", "b"});
        picker.session.dismiss();
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "finished 1"}));
    }

    void targetArrivingDuringTheDrainReopensThePicker()
    {
        Picker picker({"a"});
        QVERIFY(picker.launch());
        picker.session.dismiss();
        picker.forward(QStringLiteral("b"));
        // Logged with the new target already current.
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "show b"}));
        picker.complete("a");
        Picker::step();
        QCOMPARE(picker.queue.currentRaw(), QStringLiteral("b"));
        QCOMPARE(picker.log.size(), 3);
        QVERIFY(picker.launch());
        picker.complete("b");
        Picker::step();
        QCOMPARE(picker.launcher.transports.last().request.selectedUrl, QStringLiteral("b"));
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "show b", "hide", "finished 0"}));
    }

    // Esc and copy act on the current target while a launch is outstanding.
    void escapeKeepsTheOutstandingLaunch()
    {
        Picker picker({"a", "b"});
        QVERIFY(picker.launch());
        QVERIFY(picker.queue.removeCurrent()); // Esc on a, already launching
        QCOMPARE(picker.queue.currentRaw(), QStringLiteral("b"));
        picker.complete("a");
        Picker::step();
        QCOMPARE(picker.queue.currentRaw(), QStringLiteral("b")); // not a's to remove
        QVERIFY(picker.queue.removeCurrent());
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "finished 0"}));
    }

    void copyKeepsTheOutstandingLaunch()
    {
        // Hides wl-copy, so the test never starts a clipboard daemon.
        const QByteArray path = qgetenv("PATH");
        const auto restore = qScopeGuard([path] { qputenv("PATH", path); });
        qputenv("PATH", "/nonexistent");

        Picker picker({"a", "b"});
        QVERIFY(picker.launch());
        picker.queue.moveCursor(1);
        picker.launcher.copyToClipboard(QStringLiteral("https://b.example/?x=%26"));
        QCOMPARE(QGuiApplication::clipboard()->text(),
                 QStringLiteral("https://b.example/?x=%26"));
        QCOMPARE(picker.queue.currentRaw(), QStringLiteral("a"));
        picker.complete("a");
        QCOMPARE(picker.queue.count(), 0);
        Picker::step();
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "finished 0"}));
    }

    void keysReachingAHiddenPickerDoNothing()
    {
        Picker picker({"a"});
        QGuiApplication::clipboard()->setText(QStringLiteral("kept"));
        QVERIFY(picker.launch());
        picker.session.dismiss();
        QSignalSpy copied(&picker.launcher, &Launcher::copied);
        QVERIFY(!picker.launch());
        picker.launcher.copyToClipboard(picker.queue.currentRaw());
        QVERIFY(!picker.queue.removeCurrent());
        picker.queue.clear();
        QCOMPARE(copied.size(), 0);
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("kept"));
        picker.complete("a");
        Picker::step();
        QCOMPARE(picker.launcher.transports.size(), 1);
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "finished 0"}));
    }

    // The real command path: a script reports what it was started with.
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
        FakeActivation activation;
        QWindow window;
        Launcher launcher;
        launcher.setActivationSource(&activation, &window);
        launcher.setShellIntegrationRestore(true, QStringLiteral("original"));
        Target target;
        target.raw = QStringLiteral("https://a.example/?q=%20&x=1");
        launcher.setTarget(target, 1);
        QSignalSpy launched(&launcher, &Launcher::launched);
        QVERIFY(QDir::setCurrent(dir.path()));
        const QString intended = QDir::currentPath();
        QVERIFY(launcher.launch(
            QStringLiteral("sh \"%1\" --flag %u").arg(script.fileName())));
        QVERIFY(QDir::setCurrent(QDir::rootPath()));
        activation.completeLast("the-token");
        QTRY_COMPARE(launched.size(), 1);
        QTRY_VERIFY(QFile::exists(captured));
        QFile result(captured);
        QVERIFY(result.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(result.readAll()).split(QLatin1Char('\n')),
                 (QStringList{intended, "the-token", "original", "--flag", target.raw, ""}));
    }

    void missingProgramIsReported()
    {
        Launcher launcher;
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

QTEST_MAIN(LauncherRequestsTest)
#include "launcher-requests.moc"
