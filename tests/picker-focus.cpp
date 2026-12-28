#include "launcher.h"
#include "pickersession.h"
#include "pickerwindow.h"
#include "platform.h"
#include "queue.h"
#include "recording-backend.h"
#include "transport.h"

#include <QQuickWindow>
#include <QSignalSpy>
#include <QtTest>

using namespace Luch;

namespace {
// Stands in for the platform: reports events of the desktop, and counts how often
// the picker was brought to the front.
struct RecordingPlatform {
    bool canWatch = true;
    std::function<void(DesktopEvent)> report;
    int shows = 0;
    int reclaims = 0;
} platform;
} // namespace

void Platform::configurePickerWindow(QQuickWindow *) {}

void Platform::showPickerWindow(QQuickWindow *window)
{
    ++platform.shows;
    window->show();
}

void Platform::reclaimFront()
{
    ++platform.reclaims;
}

std::unique_ptr<DesktopWatch> Platform::watchDesktop(std::function<void(DesktopEvent)> report)
{
    platform.report = std::move(report);
    return platform.canWatch ? std::make_unique<DesktopWatch>() : nullptr;
}

namespace {
// The window with the links it shows, wired as main.cpp wires them on macOS.
struct PickerWithLinks {
    TargetQueue queue;
    RecordingBackend backend;
    Launcher launcher{backend};
    PickerSession session{&queue, &launcher};
    QQuickWindow window;
    PickerWindow picker{&window};

    explicit PickerWithLinks(int links)
    {
        QObject::connect(&session, &PickerSession::showRequested, &picker, &PickerWindow::show);
        QObject::connect(&session, &PickerSession::hideRequested, &picker, &PickerWindow::hide);
        QObject::connect(&picker, &PickerWindow::dismissed, &session, &PickerSession::dismiss);
        QObject::connect(&session, &PickerSession::focusWanted, &picker,
                         &PickerWindow::takeFocus);
        picker.setFocusLossAnswer([this] { return session.focusLossAnswer(); });
        while (links-- > 0)
            addLink();
        session.start();
    }

    void addLink() { queue.append(queue.reserveIdentity(), {}, {}); }
};
} // namespace

// Who caused the focus loss decides whether the picker goes away.
class PickerFocusTest : public QObject
{
    Q_OBJECT

    static void send(QWindow &window, QEvent::Type type)
    {
        QEvent event(type);
        QCoreApplication::sendEvent(&window, &event);
    }

private Q_SLOTS:
    void init() { platform = {}; }

    void losingFocusWithoutUserInputFollowsTheAnswer_data()
    {
        QTest::addColumn<FocusLoss>("answer");
        QTest::addColumn<int>("focusRequests");
        QTest::newRow("links wait or a launch is outstanding") << FocusLoss::Ignore << 0;
        QTest::newRow("links are left") << FocusLoss::TakeBack << 1;
    }

    void losingFocusWithoutUserInputFollowsTheAnswer()
    {
        QFETCH(FocusLoss, answer);
        QFETCH(int, focusRequests);
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([answer] { return answer; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        // A browser can activate itself more than once.
        for (int loss = 1; loss <= 3; ++loss) {
            send(window, QEvent::WindowActivate);
            send(window, QEvent::WindowDeactivate);
            QCoreApplication::processEvents();
            QVERIFY(window.isVisible());
            QCOMPARE(dismissed.size(), 0);
            QCOMPARE(platform.shows, 1 + focusRequests * loss);
            QCOMPARE(platform.reclaims, focusRequests * loss);
        }
    }

    void aSingleLinkSurvivesAnotherApp()
    {
        PickerWithLinks open(1);
        send(open.window, QEvent::WindowActivate);
        platform.report(DesktopEvent::OtherAppActivated);
        send(open.window, QEvent::WindowDeactivate);
        QVERIFY(open.window.isVisible());
        QCOMPARE(open.queue.count(), 1);
        QCOMPARE(platform.shows, 1); // and leaves the focus to the other app
    }

    void aLinkThatArrivesTakesTheFocusOnlyIfThePickerLostIt()
    {
        PickerWithLinks open(1);
        send(open.window, QEvent::WindowActivate);
        open.addLink();
        QCOMPARE(platform.shows, 1);
        send(open.window, QEvent::WindowDeactivate);
        open.addLink();
        QCOMPARE(platform.shows, 2);
        send(open.window, QEvent::WindowActivate);
        open.addLink();
        QCOMPARE(platform.shows, 2);

        platform.report(DesktopEvent::UserLeaving);
        send(open.window, QEvent::WindowDeactivate);
        QVERIFY(!open.window.isVisible());
        QCOMPARE(open.queue.count(), 0);
    }

    // The click on that link in the other app is over when it arrives.
    void inputBeforeALinkArrivedDoesNotDismiss()
    {
        PickerWithLinks open(1);
        send(open.window, QEvent::WindowActivate);
        send(open.window, QEvent::WindowDeactivate);
        platform.report(DesktopEvent::UserLeaving);
        open.addLink();
        QCOMPARE(platform.shows, 2);
        platform.report(DesktopEvent::OtherAppActivated);
        QVERIFY(open.window.isVisible());
        QCOMPARE(open.queue.count(), 2);
    }

    void aHiddenPickerDoesNotTakeTheFocus()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.takeFocus();
        QCOMPARE(platform.shows, 0);
        QVERIFY(!window.isVisible());
    }

    // A click outside, a click on the Dock, Cmd+Tab.
    void theUserAlwaysDismisses()
    {
        for (const FocusLoss answer : {FocusLoss::Ignore, FocusLoss::TakeBack}) {
            QQuickWindow window;
            PickerWindow picker(&window);
            picker.setFocusLossAnswer([answer] { return answer; });
            QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
            picker.show();
            send(window, QEvent::WindowActivate);
            platform.report(DesktopEvent::PickerInput);
            platform.report(DesktopEvent::UserLeaving);
            send(window, QEvent::WindowDeactivate);
            QCOMPARE(dismissed.size(), 1);
            QVERIFY(!window.isVisible());
        }
    }

    // Another app took the focus, the user came back and then left.
    void aPickerThatStayedOpenStillClosesForTheUser()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([] { return FocusLoss::Ignore; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        send(window, QEvent::WindowActivate);
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 0);
        platform.report(DesktopEvent::UserLeaving); // at work in the other app
        QCOMPARE(dismissed.size(), 0);
        send(window, QEvent::WindowActivate);
        platform.report(DesktopEvent::UserLeaving);
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 1);
        QVERIFY(!window.isVisible());
    }

    // Where the platform cannot tell, it was the user.
    void anUnknownCauseDismisses()
    {
        QQuickWindow window;
        platform.canWatch = false;
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([] { return FocusLoss::TakeBack; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        send(window, QEvent::WindowActivate);
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 1);
    }

    // The key or click that picked the browser, also in a shortcut with Command.
    void inputThePickerReceivedIsNotALoss()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([] { return FocusLoss::TakeBack; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        send(window, QEvent::WindowActivate);
        platform.report(DesktopEvent::PickerInput);
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 0);

        send(window, QEvent::WindowActivate);
        platform.report(DesktopEvent::UserLeaving);
        platform.report(DesktopEvent::PickerInput);
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 0);
        QVERIFY(window.isVisible());
    }

    // What the user did in the other app says nothing about the next loss.
    void inputBeforeThePickerBecameActiveIsForgotten()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([] { return FocusLoss::TakeBack; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        platform.report(DesktopEvent::UserLeaving);
        send(window, QEvent::WindowActivate);
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 0);
        QVERIFY(window.isVisible());
    }

    // A browser that has to start first takes the focus long after it was asked.
    void aLateBrowserDoesNotKeepTheFocusOfARestoredPicker()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([] { return FocusLoss::TakeBack; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        send(window, QEvent::WindowActivate);
        picker.restore();
        QCOMPARE(platform.shows, 2);
        send(window, QEvent::WindowDeactivate);
        QCoreApplication::processEvents();
        QCOMPARE(platform.shows, 3);
        QCOMPARE(dismissed.size(), 0);
        QVERIFY(window.isVisible());
    }

    // The browser takes the focus back before the picker's window has it.
    void aBrowserThatOvertakesThePickerLosesTheFocusAgain()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([] { return FocusLoss::TakeBack; });
        picker.show();
        send(window, QEvent::WindowActivate);
        platform.report(DesktopEvent::OtherAppActivated); // its loss follows
        QCoreApplication::processEvents();
        QCOMPARE(platform.shows, 1);
        send(window, QEvent::WindowDeactivate);
        QCoreApplication::processEvents();
        QCOMPARE(platform.shows, 2);
        platform.report(DesktopEvent::OtherAppActivated);
        QCoreApplication::processEvents();
        QCOMPARE(platform.shows, 3);
        send(window, QEvent::WindowActivate);
        platform.report(DesktopEvent::OtherAppActivated);
        QCoreApplication::processEvents();
        QCOMPARE(platform.shows, 3);
        QVERIFY(window.isVisible());
    }

    void theUserCanOvertakeThePickerToo()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([] { return FocusLoss::TakeBack; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        QCoreApplication::processEvents(); // the window's own activation
        send(window, QEvent::WindowActivate);
        send(window, QEvent::WindowDeactivate);
        QCoreApplication::processEvents();
        platform.report(DesktopEvent::UserLeaving);
        platform.report(DesktopEvent::OtherAppActivated);
        QCOMPARE(dismissed.size(), 1);
        QVERIFY(!window.isVisible());
    }

    // It stays open without the focus: what other apps do is not a loss.
    void aPickerThatDoesNotWantTheFocusIgnoresOtherApps()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([] { return FocusLoss::Ignore; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        send(window, QEvent::WindowActivate);
        send(window, QEvent::WindowDeactivate);
        platform.report(DesktopEvent::UserLeaving);
        platform.report(DesktopEvent::OtherAppActivated);
        QCoreApplication::processEvents();
        QCOMPARE(dismissed.size(), 0);
        QCOMPARE(platform.shows, 1);
        QVERIFY(window.isVisible());
    }

    void aPickerHiddenMeanwhileDoesNotComeBack()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([] { return FocusLoss::TakeBack; });
        picker.show();
        send(window, QEvent::WindowActivate);
        send(window, QEvent::WindowDeactivate);
        picker.hide();
        QCoreApplication::processEvents();
        QCOMPARE(platform.shows, 1);
        QVERIFY(!window.isVisible());
    }
};

QTEST_MAIN(PickerFocusTest)
#include "picker-focus.moc"
