#include "pickerwindow_mac.h"

#include <QtTest>

using namespace Luch;

class MacUserInputTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void pickerInput_data()
    {
        QTest::addColumn<bool>("modifiersChanged");
        QTest::addColumn<bool>("commandWasDown");
        QTest::addColumn<bool>("commandIsDown");
        QTest::addColumn<std::optional<DesktopEvent>>("expected");
        using Input = std::optional<DesktopEvent>;
        QTest::newRow("a key or click") << false << false << false << Input(DesktopEvent::PickerInput);
        QTest::newRow("Cmd+C") << false << true << true << Input(DesktopEvent::PickerInput);
        QTest::newRow("Command goes down") << true << false << true << Input(DesktopEvent::UserLeaving);
        QTest::newRow("Shift joins Command") << true << true << true << Input();
        // Cmd+Tab switches when Command goes up: that must not undo the above.
        QTest::newRow("Command goes up") << true << true << false << Input();
        QTest::newRow("Shift alone") << true << false << false << Input();
    }

    void pickerInput()
    {
        QFETCH(bool, modifiersChanged);
        QFETCH(bool, commandWasDown);
        QFETCH(bool, commandIsDown);
        QFETCH(std::optional<DesktopEvent>, expected);
        QVERIFY(classifyPickerInput(modifiersChanged, commandWasDown, commandIsDown) == expected);
    }
};

QTEST_GUILESS_MAIN(MacUserInputTest)
#include "mac-user-input.moc"
