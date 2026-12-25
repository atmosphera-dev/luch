#include "pickerwindow.h"
#include "platform.h"

#include <QQuickWindow>
#include <QSignalSpy>
#include <QtTest>

using namespace Luch;

namespace {
// Stands in for the platform: the user's input so far, and how often the picker
// was brought to the front.
struct RecordingPlatform {
    std::optional<quint64> inputs = 7;
    int shows = 0;
} platform;
} // namespace

void Platform::configurePickerWindow(QQuickWindow *) {}

void Platform::showPickerWindow(QQuickWindow *window)
{
    ++platform.shows;
    window->show();
}

std::optional<quint64> Platform::userInputCount()
{
    return platform.inputs;
}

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
        QTest::addColumn<bool>("staysOpen");
        QTest::addColumn<int>("focusRequests");
        QTest::newRow("dismiss") << FocusLoss::Dismiss << false << 0;
        QTest::newRow("links wait or a launch is outstanding")
            << FocusLoss::Ignore << true << 0;
        QTest::newRow("links are left") << FocusLoss::TakeBack << true << 1;
    }

    void losingFocusWithoutUserInputFollowsTheAnswer()
    {
        QFETCH(FocusLoss, answer);
        QFETCH(bool, staysOpen);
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
            QCOMPARE(window.isVisible(), staysOpen);
            QCOMPARE(dismissed.size(), staysOpen ? 0 : 1);
            QCOMPARE(platform.shows, 1 + focusRequests * loss);
            if (!staysOpen)
                break;
        }
    }

    // A click outside, a click on the Dock, Cmd+Tab.
    void theUserAlwaysDismisses()
    {
        for (const FocusLoss answer :
             {FocusLoss::Dismiss, FocusLoss::Ignore, FocusLoss::TakeBack}) {
            QQuickWindow window;
            PickerWindow picker(&window);
            picker.setFocusLossAnswer([answer] { return answer; });
            QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
            picker.show();
            send(window, QEvent::WindowActivate);
            ++*platform.inputs;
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
        ++*platform.inputs;
        send(window, QEvent::WindowActivate);
        ++*platform.inputs;
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 1);
        QVERIFY(!window.isVisible());
    }

    // Where the platform cannot tell, it was the user.
    void anUnknownCauseDismisses()
    {
        QQuickWindow window;
        platform.inputs.reset();
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([] { return FocusLoss::TakeBack; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        send(window, QEvent::WindowActivate);
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 1);
    }

    // The key or click that picked the browser is not what took the focus.
    void inputThePickerReceivedIsNotALoss()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.setFocusLossAnswer([] { return FocusLoss::TakeBack; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        send(window, QEvent::WindowActivate);
        ++*platform.inputs;
        QKeyEvent key(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(&window, &key);
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 0);

        send(window, QEvent::WindowActivate);
        ++*platform.inputs;
        QMouseEvent click(QEvent::MouseButtonPress, QPointF(1, 1), QPointF(1, 1),
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&window, &click);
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
