#include "focustoken.h"
#include "launcher.h"
#include "openrequests.h"
#include "pickersession.h"
#include "queue.h"
#include "recording-backend.h"
#include "transport.h"

#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QSignalSpy>
#include <QTimer>
#include <QWindow>
#include <QtTest>

#include <memory>
#include <utility>

using namespace Luch;

class FakeActivation : public FocusTokenRequester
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

// The launcher between a running browser and a platform that both only record.
class RecordingLauncher : public RecordingBackend, public Launcher
{
public:
    QList<Delivery> transports;
    DeliveryCallback held; // every reply is held until answer()
    bool transportAccepts = true;

    RecordingLauncher()
        : Launcher(static_cast<RecordingBackend &>(*this),
                   std::make_unique<RecordingTransport>(*this))
    {
    }

    void answer()
    {
        const auto done = std::exchange(held, nullptr);
        QVERIFY(done);
        done(transportAccepts); // may delete us
    }

private:
    class RecordingTransport : public Transport
    {
    public:
        explicit RecordingTransport(RecordingLauncher &launcher)
            : m_launcher(launcher)
        {
        }
        void open(const LaunchRequest &request, const QString &token,
                  DeliveryCallback done) override
        {
            QVERIFY(!m_launcher.held); // one at a time
            m_launcher.transports.append({request, token});
            m_launcher.held = std::move(done);
        }

    private:
        RecordingLauncher &m_launcher;
    };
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
    QStringList restored; // the current target each time
    int focusWanted = 0;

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
        QObject::connect(&session, &PickerSession::restoreRequested, &launcher, [this] {
            restored << queue.currentRaw();
        });
        QObject::connect(&session, &PickerSession::focusWanted, &launcher,
                         [this] { ++focusWanted; });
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
        picker.launcher.environmentMark = QStringLiteral("original");
        picker.launcher.setPresentedUrl(QStringLiteral("a-selected"));
        QVERIFY(picker.launcher.launch(QStringLiteral("browser --private %u"),
                                       QStringLiteral("org.example.Browser"), true));
        picker.launcher.setPresentedUrl(QStringLiteral("a-later"));
        picker.launcher.environmentMark = QStringLiteral("later");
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
        QCOMPARE(delivery.request.environment.value(QStringLiteral("LUCH_TEST_MARK")),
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
        Picker picker({"a", "b"});
        QVERIFY(picker.launch());
        picker.queue.moveCursor(1);
        picker.launcher.copyToClipboard(QStringLiteral("https://b.example/?x=%26"));
        QCOMPARE(QGuiApplication::clipboard()->text(),
                 QStringLiteral("https://b.example/?x=%26"));
        QCOMPARE(picker.launcher.clipboards,
                 QStringList{QStringLiteral("https://b.example/?x=%26")});
        QCOMPARE(picker.queue.currentRaw(), QStringLiteral("a"));
        picker.complete("a");
        QCOMPARE(picker.queue.count(), 0);
        Picker::step();
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "finished 0"}));
    }

    void aFailedCopyKeepsTheLink()
    {
        Picker picker({"a"});
        picker.launcher.copies = false;
        QSignalSpy failed(&picker.launcher, &Launcher::launchFailed);
        picker.launcher.copyToClipboard(QStringLiteral("https://a.example/"));
        Picker::step();
        QCOMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toULongLong(), picker.queue.currentId());
        QCOMPARE(picker.queue.currentRaw(), QStringLiteral("a"));
        QCOMPARE(picker.log, QStringList{"show a"});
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

    // An application gets the exact selected URL and nothing else, and no
    // running browser is asked first.
    void applicationGetsTheExactUrl_data()
    {
        QTest::addColumn<bool>("file");
        QTest::newRow("web link") << false;
        QTest::newRow("local file") << true;
    }

    void applicationGetsTheExactUrl()
    {
        QFETCH(bool, file);
        const QString path = QStringLiteral("/Applications/Browser %u.app");
        RecordingLauncher launcher;
        launcher.applicationPath = path;
        Target target;
        target.raw = target.urlForm = QStringLiteral("https://example.test/");
        QString expected = QStringLiteral("https://example.test/search?q=a%23b#details");
        if (file) {
            target.kind = Target::HtmlFile;
            target.path = target.raw = QStringLiteral("/some folder/report #%.html");
            target.urlForm = expected =
                QStringLiteral("file:///some%20folder/report%20%23%25.html");
        } else {
            launcher.setPresentedUrl(expected);
        }
        launcher.setTarget(target, 1);
        FakeActivation activation;
        QWindow window;
        if (file)
            launcher.setActivationSource(&activation, &window);
        QVERIFY(launcher.launch(path));
        if (file)
            activation.completeLast("");
        QCOMPARE(launcher.applications.size(), 1);
        QCOMPARE(launcher.applications.first().program, path);
        QCOMPARE(launcher.applications.first().arguments, QStringList{expected});
        QCOMPARE(launcher.applications.first().selectedUrl, expected);
        // The browser comes to the front only if focus follows the link.
        QCOMPARE(launcher.applications.first().activate, file);
        QVERIFY(launcher.transports.isEmpty());
        QVERIFY(launcher.commands.isEmpty());
        QVERIFY(launcher.isBusy());
    }

    void applicationAnswerCompletesItsOwnTarget()
    {
        Picker picker({"a", "b", "c"});
        picker.launcher.applicationPath = QStringLiteral("/Browser.app");
        QSignalSpy launched(&picker.launcher, &Launcher::launched);
        QSignalSpy failed(&picker.launcher, &Launcher::launchFailed);
        QVERIFY(picker.launch("/Browser.app"));
        picker.activation.completeLast("");
        QVERIFY(!picker.launch("/Browser.app")); // a repeat on the same target
        picker.queue.moveCursor(1);
        QVERIFY(picker.launch("/Browser.app"));
        picker.queue.moveCursor(1);
        QCOMPARE(picker.launcher.applications.size(), 1); // b waits for a
        QCOMPARE(launched.size(), 0);

        picker.launcher.answerApplication(true);
        QCOMPARE(launched.size(), 1);
        QCOMPARE(launched.first().first().toULongLong(), 1ull);
        QCOMPARE(picker.queue.currentRaw(), QStringLiteral("c"));
        QCOMPARE(picker.restored, QStringList{"c"});

        Picker::step();
        picker.activation.completeLast("");
        QCOMPARE(picker.launcher.applications.last().selectedUrl, QStringLiteral("b"));
        picker.launcher.answerApplication(false, QStringLiteral("not opened"));
        QCOMPARE(failed.size(), 1);
        QCOMPARE(failed.first().at(0).toULongLong(), 2ull);
        QCOMPARE(failed.first().at(1).toString(), QStringLiteral("not opened"));
        // b stays, with its error, and the picker comes back for it.
        QCOMPARE(picker.queue.count(), 2);
        QCOMPARE(picker.restored, (QStringList{"c", "c"}));
        QCOMPARE(picker.log, QStringList{"show a"});
    }

    void anotherProgramMayTakeTheFocusOnlyOnceItWasStarted()
    {
        Picker picker({"a", "b"});
        QVERIFY(!picker.launch(""));
        QVERIFY(picker.restored.isEmpty());
        picker.launcher.transportAccepts = false;
        picker.launcher.commandStarts = false;
        QVERIFY(picker.launch());
        picker.complete("token");
        Picker::step();
        QVERIFY(picker.restored.isEmpty());
        picker.launcher.commandStarts = true;
        QVERIFY(picker.launch());
        picker.complete("token");
        QCOMPARE(picker.restored, QStringList{"b"});
    }

    void applicationAnswerAfterTheLauncherIsGoneIsIgnored()
    {
        RecordingBackend backend;
        backend.applicationPath = QStringLiteral("/Browser.app");
        {
            Launcher launcher(backend);
            launcher.setTarget(Target(), 1);
            QVERIFY(launcher.launch(backend.applicationPath));
        }
        backend.answerApplication(true);
    }

    // What to do when something other than the user takes the focus.
    void linksAreKeptWhenAnotherAppTakesTheFocus()
    {
        Picker picker({"a", "b"});
        QCOMPARE(picker.session.focusLossAnswer(), FocusLoss::Ignore);
        QVERIFY(picker.queue.removeCurrent()); // dismissed, not opened
        QCOMPARE(picker.queue.count(), 1);
        QCOMPARE(picker.session.focusLossAnswer(), FocusLoss::Ignore);
        picker.forward(QStringLiteral("c"));
        QCOMPARE(picker.session.focusLossAnswer(), FocusLoss::Ignore);
    }

    void aLinkWantsTheFocusOnlyForAPickerThatIsAlreadyShown()
    {
        Picker picker({"a", "b"});
        QCOMPARE(picker.focusWanted, 0); // both came before the picker
        picker.forward(QStringLiteral("c"));
        QCOMPARE(picker.focusWanted, 1);
        QVERIFY(picker.launch());
        picker.session.dismiss();
        picker.forward(QStringLiteral("d")); // shows the picker again
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "show d"}));
        QCOMPARE(picker.focusWanted, 1);
        picker.forward(QStringLiteral("e"));
        QCOMPARE(picker.focusWanted, 2);
    }

    void focusIsTakenBackForLinksLeftAfterALaunch()
    {
        Picker picker({"a", "b", "c"});
        picker.launcher.applicationPath = QStringLiteral("/Browser.app");
        QVERIFY(picker.launch("/Browser.app"));
        QCOMPARE(picker.session.focusLossAnswer(), FocusLoss::Ignore);
        picker.activation.completeLast("");
        QCOMPARE(picker.session.focusLossAnswer(), FocusLoss::Ignore);
        picker.launcher.answerApplication(false, QStringLiteral("not opened"));
        Picker::step();
        // Even an open that failed may have brought the browser to the front.
        QCOMPARE(picker.session.focusLossAnswer(), FocusLoss::TakeBack);

        QVERIFY(picker.launch("/Browser.app"));
        picker.activation.completeLast("");
        picker.launcher.answerApplication(true);
        // The browser may come to the front before the launcher has settled.
        QCOMPARE(picker.session.focusLossAnswer(), FocusLoss::TakeBack);
        Picker::step();
        QCOMPARE(picker.session.focusLossAnswer(), FocusLoss::TakeBack);
        QVERIFY(picker.queue.removeCurrent());
        QCOMPARE(picker.session.focusLossAnswer(), FocusLoss::TakeBack); // c is left
    }

    // The system's own links and forwarded ones come through one buffer.
    void linkFromTheSystemReopensADrainingPicker()
    {
        Picker picker({"a"});
        picker.launcher.applicationPath = QStringLiteral("/Browser.app");
        OpenRequests requests;
        connect(&requests, &OpenRequests::targetArrived, this,
                [&picker](const QString &url) { picker.forward(url); });
        requests.beginDelivery();
        QVERIFY(picker.launch("/Browser.app"));
        picker.activation.completeLast("");
        picker.session.dismiss();
        QCOMPARE(picker.log, (QStringList{"show a", "hide"}));

        requests.submit(QStringLiteral("b"));
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "show b"}));
        picker.launcher.answerApplication(true);
        Picker::step();
        QCOMPARE(picker.queue.currentRaw(), QStringLiteral("b"));
        QCOMPARE(picker.restored, QStringList{"b"});
        picker.session.dismiss();
        QCOMPARE(picker.log, (QStringList{"show a", "hide", "show b", "hide", "finished 0"}));
    }
};

QTEST_MAIN(LauncherRequestsTest)
#include "launcher-requests.moc"
