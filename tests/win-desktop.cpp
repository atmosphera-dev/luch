#include "test-config-home.h"

#include "pickerwindow.h"
#include "platform.h"
#include "win-other-app.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QProcess>
#include <QQuickWindow>
#include <QScreen>
#include <QSignalSpy>
#include <QtTest>

#include <utility>

using namespace Luch;

namespace {

HWND handleOf(const QWindow &window)
{
    return reinterpret_cast<HWND>(window.winId());
}

QPoint middleOf(HWND window)
{
    RECT place = {};
    GetWindowRect(window, &place);
    return {(place.left + place.right) / 2, (place.top + place.bottom) / 2};
}

QPoint cornerOf(HWND window)
{
    RECT place = {};
    GetWindowRect(window, &place);
    return {place.left + 2, place.top + 2};
}

HWND windowAt(QPoint place)
{
    return WindowFromPoint({place.x(), place.y()});
}

DWORD processOf(HWND window)
{
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process;
}

// The visible window of a process that stays on top: Luch's picker.
HWND pickerOf(DWORD process)
{
    struct Search { DWORD process; HWND found; } search{process, nullptr};
    EnumWindows([](HWND window, LPARAM data) -> BOOL {
        auto &search = *reinterpret_cast<Search *>(data);
        if (processOf(window) == search.process && IsWindowVisible(window)
            && GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST)
            search.found = window;
        return !search.found;
    }, reinterpret_cast<LPARAM>(&search));
    return search.found;
}

bool isRunning(DWORD process)
{
    const HANDLE handle = OpenProcess(SYNCHRONIZE, FALSE, process);
    const bool running = handle && WaitForSingleObject(handle, 0) == WAIT_TIMEOUT;
    CloseHandle(handle);
    return running;
}

// Blocks this thread, as starting a browser can, until the window has the front.
bool blockUntilInFront(HWND window)
{
    for (int i = 0; i < 1000 && GetForegroundWindow() != window; ++i)
        Sleep(10);
    return GetForegroundWindow() == window;
}

struct ClickedWindow : QQuickWindow {
    int clicks = 0;
    void mouseReleaseEvent(QMouseEvent *) override { ++clicks; }
};

struct Picker {
    ClickedWindow window;
    PickerWindow picker{&window};
    QSignalSpy dismissed{&picker, &PickerWindow::dismissed};

    explicit Picker(FocusLoss answer = FocusLoss::Ignore)
    {
        window.resize(500, 278);
        window.setColor(Qt::darkCyan);
        picker.setFocusLossAnswer([answer] { return answer; });
    }

    HWND handle() const { return handleOf(window); }
    bool hasFocus() const { return window.isActive() && GetForegroundWindow() == handle(); }
};

} // namespace

// The real desktop, with another app and the input of a user. Needs a session
// that shows windows and takes input.
class WindowsDesktopTest : public QObject
{
    Q_OBJECT

    QProcess m_otherProcess;
    HWND m_other = nullptr;
    QList<DWORD> m_started;

    LRESULT tellOther(OtherApp::Request request, quint32 first = 0, quint32 second = 0) const
    {
        return SendMessageW(m_other, request, first, second);
    }

    bool click(QPoint place) const { return tellOther(OtherApp::Click, place.x(), place.y()); }
    bool type(WORD key, WORD second = 0) const { return tellOther(OtherApp::Type, key, second); }

    // Not in the middle, where the picker is.
    bool clickOther() const
    {
        RECT place = {};
        GetWindowRect(m_other, &place);
        return click(QPoint(place.left + 30, place.bottom - 30));
    }

    bool open(Picker &picker)
    {
        if (!tellOther(OtherApp::LetIntoFront, GetCurrentProcessId()))
            return false;
        picker.picker.show();
        return QTest::qWaitFor([&picker] { return picker.hasFocus(); });
    }

    DWORD startLuch(int link)
    {
        m_started << DWORD(tellOther(OtherApp::OpenLink, link));
        return m_started.constLast();
    }

    // As a browser that Luch started. To name its process would hand over the right
    // to the front, and the picker could not come back for the next link.
    bool otherTakesFront()
    {
        return AllowSetForegroundWindow(ASFW_ANY) && tellOther(OtherApp::ComeToFront);
    }

private Q_SLOTS:
    void initTestCase()
    {
        m_otherProcess.start(QCoreApplication::applicationFilePath(),
                             {QString::fromLatin1(OtherApp::kSwitch)});
        QVERIFY(m_otherProcess.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT((m_other = FindWindowW(OtherApp::kClass, nullptr)), 10000);
        QTRY_VERIFY(IsWindowVisible(m_other));
        if (!clickOther() || !QTest::qWaitFor([this] { return GetForegroundWindow() == m_other; })) {
            QVERIFY2(!qEnvironmentVariableIsSet("CI"), "the build machine lost its desktop");
            QSKIP("This session has no desktop that takes input.");
        }
    }

    void init()
    {
        QVERIFY(clickOther());
        QTRY_COMPARE(GetForegroundWindow(), m_other);
    }

    void cleanup()
    {
        const QList<DWORD> started = std::exchange(m_started, {});
        if (!QTest::currentTestFailed())
            return; // they have ended
        for (const DWORD process : started) {
            if (const HANDLE luch = OpenProcess(PROCESS_TERMINATE, FALSE, process)) {
                TerminateProcess(luch, 1);
                CloseHandle(luch);
            }
        }
    }

    void cleanupTestCase()
    {
        PostMessageW(m_other, WM_CLOSE, 0, 0);
        QVERIFY(m_otherProcess.waitForFinished());
    }

    // Also the second time: hiding it destroys the native window.
    void itOpensOnTopWithTheFocusAndWithoutATaskbarButton()
    {
        Picker picker;
        for (int i = 0; i < 2; ++i) {
            QVERIFY(clickOther());
            QTRY_COMPARE(GetForegroundWindow(), m_other);
            QVERIFY(open(picker));
            const LONG_PTR style = GetWindowLongPtrW(picker.handle(), GWL_EXSTYLE);
            QVERIFY(style & WS_EX_TOPMOST);
            QVERIFY(style & WS_EX_TOOLWINDOW);
            QVERIFY(!(style & (WS_EX_APPWINDOW | WS_EX_NOACTIVATE)));
            const QPoint offset = picker.window.geometry().center()
                - picker.window.screen()->geometry().center();
            QVERIFY2(offset.manhattanLength() <= 2, qPrintable(QDebug::toString(offset)));
            picker.picker.hide();
        }
        QCOMPARE(picker.dismissed.size(), 0);
    }

    void aClickElsewhereClosesIt_data()
    {
        QTest::addColumn<bool>("busy");
        QTest::newRow("input arrives before the loss") << false;
        QTest::newRow("both wait") << true;
    }

    void aClickElsewhereClosesIt()
    {
        QFETCH(bool, busy);
        Picker picker;
        QVERIFY(open(picker));
        QVERIFY(clickOther());
        if (busy)
            QVERIFY(blockUntilInFront(m_other));
        QTRY_COMPARE(picker.dismissed.size(), 1);
        QVERIFY(!picker.window.isVisible());
    }

    void anotherAppInFrontDoesNotCloseIt()
    {
        Picker picker;
        QVERIFY(open(picker));
        // The click that chose the browser is not what takes the focus.
        QVERIFY(click(middleOf(picker.handle())));
        QTRY_COMPARE(picker.window.clicks, 1);
        QVERIFY(otherTakesFront());
        QTRY_VERIFY(!picker.window.isActive());
        QVERIFY(picker.window.isVisible());
        QCOMPARE(picker.dismissed.size(), 0);

        // The user comes back and leaves.
        QVERIFY(click(middleOf(picker.handle())));
        QTRY_VERIFY(picker.hasFocus());
        QCOMPARE(picker.dismissed.size(), 0);
        QVERIFY(clickOther());
        QTRY_COMPARE(picker.dismissed.size(), 1);
    }

    // The browser came by itself. The user was quicker than the picker.
    void aClickInTheBrowserIsNotTheReasonThatItCame()
    {
        Picker picker;
        QVERIFY(open(picker));
        QVERIFY(otherTakesFront());
        QVERIFY(blockUntilInFront(m_other));
        QVERIFY(clickOther());
        QTRY_VERIFY(!picker.window.isActive());
        QCoreApplication::processEvents();
        QCOMPARE(picker.dismissed.size(), 0);
        QVERIFY(picker.window.isVisible());
    }

    void itTakesTheFocusBackForTheNextLink_data()
    {
        QTest::addColumn<bool>("keepsRight");
        QTest::newRow("browser that leaves the right to the front") << false;
        QTest::newRow("browser that keeps it, as Chrome") << true;
    }

    void itTakesTheFocusBackForTheNextLink()
    {
        QFETCH(bool, keepsRight);
        Picker picker(FocusLoss::TakeBack);
        QVERIFY(open(picker));
        QSignalSpy activeChanged(&picker.window, &QWindow::activeChanged);
        QVERIFY(click(middleOf(picker.handle())));
        QTRY_COMPARE(picker.window.clicks, 1);
        QVERIFY(otherTakesFront());
        if (keepsRight) {
            QVERIFY(tellOther(OtherApp::KeepRightToFront));
            QVERIFY(!AllowSetForegroundWindow(GetCurrentProcessId()));
        }
        QTRY_COMPARE(activeChanged.size(), 2); // lost and back
        QVERIFY(picker.hasFocus());
        QCOMPARE(picker.dismissed.size(), 0);
    }

    void keysThatSwitchAppsCloseIt_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<int>("second");
        QTest::newRow("Alt+Tab") << VK_MENU << VK_TAB;
        QTest::newRow("Windows key") << VK_LWIN << 0;
    }

    void keysThatSwitchAppsCloseIt()
    {
        QFETCH(int, key);
        QFETCH(int, second);
        Picker picker;
        QVERIFY(open(picker));
        QVERIFY(type(WORD(key), WORD(second)));
        QTRY_COMPARE(picker.dismissed.size(), 1);
        QVERIFY(type(VK_ESCAPE)); // closes the start menu
    }

    void withoutTheFrontItStaysAndAClickActivatesIt()
    {
        // Windows lets the app come to the front that got the last input. A key goes
        // to the other app alone; the mouse is reported to Luch too.
        QVERIFY(type(VK_F24));
        QVERIFY(tellOther(OtherApp::KeepFront));
        Picker picker(FocusLoss::TakeBack);
        picker.picker.show();
        QTRY_VERIFY(picker.window.isExposed());
        QCOMPARE(GetForegroundWindow(), m_other);
        QVERIFY(!picker.window.isActive());
        QVERIFY(GetWindowLongPtrW(picker.handle(), GWL_EXSTYLE) & WS_EX_TOPMOST);

        // The next link asks again, and work goes on in the other app.
        picker.picker.takeFocus();
        QVERIFY(clickOther());
        QTest::qWait(100);
        QVERIFY(picker.window.isVisible());
        QCOMPARE(picker.dismissed.size(), 0);

        QVERIFY(click(middleOf(picker.handle())));
        QTRY_VERIFY(picker.hasFocus());
        QVERIFY(clickOther());
        QTRY_COMPARE(picker.dismissed.size(), 1);
    }

    // The program itself, started by the app that the user works in.
    void aLinkOpensItWithTheKeyboardAndTheNextOneGivesItBack()
    {
        const DWORD first = startLuch(1);
        QVERIFY(first);
        HWND picker = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((picker = pickerOf(first)), 30000);
        QTRY_COMPARE(GetForegroundWindow(), picker);

        // Between the panel and the edge of its window is the other app.
        QTRY_COMPARE(windowAt(cornerOf(picker)), m_other);
        QCOMPARE(windowAt(middleOf(picker)), picker);

        QVERIFY(tellOther(OtherApp::ComeToFront));
        QTRY_COMPARE(GetForegroundWindow(), m_other);
        QVERIFY(clickOther()); // on the next link
        const DWORD second = startLuch(2);
        QVERIFY(second);
        QTRY_VERIFY_WITH_TIMEOUT(!isRunning(second), 30000);
        QTRY_COMPARE(GetForegroundWindow(), picker);
        QVERIFY(isRunning(first));

        // Escape puts one link away.
        QVERIFY(type(VK_ESCAPE));
        QVERIFY(type(VK_ESCAPE));
        QTRY_VERIFY_WITH_TIMEOUT(!isRunning(first), 10000);
    }
};

int main(int argc, char *argv[])
{
    if (argc == 2 && qstrcmp(argv[1], OtherApp::kSwitch) == 0)
        return OtherApp::run();
    qputenv("LUCH_TEST_EXECUTABLE", LUCH_EXECUTABLE);
    qputenv("QT_QPA_PLATFORM", "windows");
    QGuiApplication app(argc, argv);
    WindowsDesktopTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "win-desktop.moc"
