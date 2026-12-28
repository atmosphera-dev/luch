#include "desktopwatch_win.h"

#include <QtTest>

#include <qt_windows.h>

using namespace Luch;

using Input = std::optional<DesktopEvent>;

class WindowsPickerInputTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void keys_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<Input>("expected");
        QTest::newRow("a letter") << int('F') << Input(DesktopEvent::PickerInput);
        QTest::newRow("Enter") << VK_RETURN << Input(DesktopEvent::PickerInput);
        QTest::newRow("Tab") << VK_TAB << Input(DesktopEvent::PickerInput);
        QTest::newRow("Alt, as in Alt+Tab") << VK_MENU << Input(DesktopEvent::UserLeaving);
        QTest::newRow("left Windows key") << VK_LWIN << Input(DesktopEvent::UserLeaving);
        QTest::newRow("right Windows key") << VK_RWIN << Input(DesktopEvent::UserLeaving);
        // They join Alt+Tab without undoing it.
        QTest::newRow("Shift") << VK_SHIFT << Input();
        QTest::newRow("Ctrl") << VK_CONTROL << Input();
    }

    void keys()
    {
        QFETCH(int, key);
        QFETCH(Input, expected);
        QVERIFY(classifyPickerMessage(WM_KEYDOWN, key) == expected);
        QVERIFY(classifyPickerMessage(WM_SYSKEYDOWN, key) == expected); // with Alt
        // Only Alt says something when it goes up: the user has stayed.
        const Input up = key == VK_MENU ? Input(DesktopEvent::PickerInput) : Input();
        QVERIFY(classifyPickerMessage(WM_KEYUP, key) == up);
        QVERIFY(classifyPickerMessage(WM_SYSKEYUP, key) == up);
    }

    void otherMessages()
    {
        QVERIFY(classifyPickerMessage(WM_POINTERDOWN, 0) == DesktopEvent::PickerInput);
        for (const auto message : {WM_POINTERUP, WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_ACTIVATE, WM_PAINT})
            QVERIFY(!classifyPickerMessage(message, VK_MENU));
    }

    void onlyPressesCount()
    {
        for (const auto press : {RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_DOWN,
                                 RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_BUTTON_4_DOWN,
                                 RI_MOUSE_BUTTON_5_DOWN,
                                 RI_MOUSE_LEFT_BUTTON_UP | RI_MOUSE_RIGHT_BUTTON_DOWN})
            QVERIFY(isMousePress(press));
        for (const auto other : {0, RI_MOUSE_LEFT_BUTTON_UP, RI_MOUSE_RIGHT_BUTTON_UP,
                                 RI_MOUSE_MIDDLE_BUTTON_UP, RI_MOUSE_BUTTON_4_UP,
                                 RI_MOUSE_BUTTON_5_UP, RI_MOUSE_WHEEL, RI_MOUSE_HWHEEL})
            QVERIFY(!isMousePress(other));
    }

    void presses()
    {
        QVERIFY(classifyMousePress(true, true) == DesktopEvent::PickerInput);
        QVERIFY(classifyMousePress(false, true) == DesktopEvent::UserLeaving);
        // At work in the app that has the front already, or coming back from it.
        QVERIFY(!classifyMousePress(false, false));
        QVERIFY(!classifyMousePress(true, false));
    }

    void anotherAppTakesTheFrontOnce()
    {
        FrontReports reports;
        QVERIFY(!reports.lostToOtherApp(true, true));
        QVERIFY(reports.lostToOtherApp(false, false));
        QVERIFY(!reports.lostToOtherApp(false, false)); // from one app to the next
        QVERIFY(!reports.lostToOtherApp(true, true));
        QVERIFY(reports.lostToOtherApp(false, false));
    }

    // Windows refused to bring it to the front.
    void aPickerThatNeverHadTheFrontLosesNothing()
    {
        FrontReports reports;
        QVERIFY(!reports.lostToOtherApp(false, false));
        QVERIFY(!reports.lostToOtherApp(false, false));
    }

    void aLateReportIsNotANewLoss()
    {
        FrontReports reports;
        QVERIFY(!reports.lostToOtherApp(true, true));
        QVERIFY(!reports.lostToOtherApp(false, true)); // the picker is back by now
        QVERIFY(!reports.lostToOtherApp(true, true));
        QVERIFY(reports.lostToOtherApp(false, false));
        // Both reports arrive after another app has overtaken the picker again.
        QVERIFY(!reports.lostToOtherApp(true, false));
        QVERIFY(reports.lostToOtherApp(false, false));
    }
};

QTEST_GUILESS_MAIN(WindowsPickerInputTest)
#include "win-picker-input.moc"
