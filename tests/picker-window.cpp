#include "pickerwindow.h"

#include <QGuiApplication>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QtTest>

using namespace Luch;

// Focus events are sent directly: their order is the subject here, not how a
// compositor produces them.
class PickerWindowTest : public QObject
{
    Q_OBJECT

    static void send(QWindow &window, QEvent::Type type)
    {
        QEvent event(type);
        QCoreApplication::sendEvent(&window, &event);
    }

private Q_SLOTS:
    void focusLossDismissesOnce()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        QVERIFY(window.isVisible());
        send(window, QEvent::WindowDeactivate); // never had focus
        QCOMPARE(dismissed.size(), 0);
        send(window, QEvent::WindowActivate);
        picker.show(); // already shown: must not forget the activation
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 1);
        QVERIFY(!window.isVisible());
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 1);
    }

    void hidingIsNotADismissal()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        send(window, QEvent::WindowActivate);
        picker.hide();
        QVERIFY(!window.isVisible());
        QVERIFY(!window.handle()); // no surface left to report focus for
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 0);

        // Late events of the hidden surface must not dismiss the next picker.
        send(window, QEvent::WindowActivate);
        picker.show();
        QVERIFY(window.isVisible());
        QVERIFY(window.handle());
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 0);
        send(window, QEvent::WindowActivate);
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 1);
    }

    void closeDismissesOnceAndCanReopen()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        QVERIFY(window.close());
        QCOMPARE(dismissed.size(), 1);
        QVERIFY(!window.isVisible());
        picker.hide();
        QCOMPARE(dismissed.size(), 1);
        picker.show();
        QVERIFY(window.isVisible());
    }

    void focusLossIsIgnoredWhileThePickerIsKeptOpen()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        bool keepOpen = true;
        picker.setKeepOpenOnDeactivate([&keepOpen] { return keepOpen; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        send(window, QEvent::WindowActivate);
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 0);
        QVERIFY(window.isVisible());
        keepOpen = false;
        send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 1);
    }

    // The browser can take focus before or after the open request completes.
    void aBrowserTakingFocusDoesNotDismissARestoredPicker_data()
    {
        QTest::addColumn<bool>("browserFocusedFirst");
        QTest::newRow("before the answer") << true;
        QTest::newRow("after the answer") << false;
    }

    void aBrowserTakingFocusDoesNotDismissARestoredPicker()
    {
        QFETCH(bool, browserFocusedFirst);
        QQuickWindow window;
        PickerWindow picker(&window);
        bool launching = false;
        picker.setKeepOpenOnDeactivate([&launching] { return launching; });
        QSignalSpy dismissed(&picker, &PickerWindow::dismissed);
        picker.show();
        send(window, QEvent::WindowActivate);
        launching = true;
        if (browserFocusedFirst)
            send(window, QEvent::WindowDeactivate);
        launching = false;
        picker.restore();
        if (!browserFocusedFirst)
            send(window, QEvent::WindowDeactivate);
        QCOMPARE(dismissed.size(), 0);
        QVERIFY(window.isVisible());

        send(window, QEvent::WindowActivate);
        send(window, QEvent::WindowDeactivate); // a click outside
        QCOMPARE(dismissed.size(), 1);
    }

    void restoringAHiddenPickerDoesNothing()
    {
        QQuickWindow window;
        PickerWindow picker(&window);
        picker.restore();
        QVERIFY(!window.isVisible());
        picker.show();
        picker.hide();
        picker.restore();
        QVERIFY(!window.isVisible());
    }
};

QTEST_MAIN(PickerWindowTest)
#include "picker-window.moc"
