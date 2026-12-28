#include "desktopwatch_win.h"

#include "platform.h"

#include <QAbstractNativeEventFilter>
#include <QDebug>
#include <QGuiApplication>
#include <QEvent>
#include <QHash>

#include <qt_windows.h>
#include <windowsx.h>

#include <utility>

namespace Luch {

std::optional<DesktopEvent> classifyPickerMessage(unsigned message, quintptr key)
{
    switch (message) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        switch (key) {
        case VK_MENU:
        case VK_LWIN:
        case VK_RWIN:
            return DesktopEvent::UserLeaving;
        case VK_CONTROL:
        case VK_SHIFT:
            return std::nullopt;
        default:
            return DesktopEvent::PickerInput;
        }
    case WM_KEYUP:
    case WM_SYSKEYUP:
        // Alt+Tab takes the front when Tab goes down. If Alt comes up here, it was for
        // nothing, and does not explain a browser that comes to the front later.
        return key == VK_MENU ? std::optional(DesktopEvent::PickerInput) : std::nullopt;
    case WM_POINTERDOWN: // a finger or a pen
        return DesktopEvent::PickerInput;
    default:
        return std::nullopt;
    }
}

bool isMousePress(unsigned short buttonFlags)
{
    return buttonFlags & (RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_DOWN
                          | RI_MOUSE_MIDDLE_BUTTON_DOWN | RI_MOUSE_BUTTON_4_DOWN
                          | RI_MOUSE_BUTTON_5_DOWN);
}

std::optional<DesktopEvent> classifyMousePress(bool onPicker, bool pickerHadFront)
{
    if (!pickerHadFront)
        return std::nullopt;
    return onPicker ? DesktopEvent::PickerInput : DesktopEvent::UserLeaving;
}

bool FrontReports::lostToOtherApp(bool pickerReported, bool pickerInFrontNow)
{
    if (pickerReported) {
        m_pickerInFront = true;
        return false;
    }
    if (pickerInFrontNow)
        return false; // it has the front back already
    return std::exchange(m_pickerInFront, false);
}

namespace {

bool belongsToLuch(HWND window)
{
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process == GetCurrentProcessId();
}

// Raw input belongs to the process: one window gets the mouse.
class RawMouse
{
public:
    ~RawMouse() { stop(); }

    bool start(HWND window)
    {
        m_previous = registered();
        m_started = registerDevice({kGenericDesktop, kMouse, RIDEV_INPUTSINK, window});
        return m_started;
    }

    void stop()
    {
        if (std::exchange(m_started, false))
            registerDevice(m_previous.value_or(
                RAWINPUTDEVICE{kGenericDesktop, kMouse, RIDEV_REMOVE, nullptr}));
    }

private:
    static constexpr USHORT kGenericDesktop = 1;
    static constexpr USHORT kMouse = 2;

    static bool registerDevice(RAWINPUTDEVICE device)
    {
        return RegisterRawInputDevices(&device, 1, sizeof device);
    }

    static std::optional<RAWINPUTDEVICE> registered()
    {
        UINT count = 0;
        GetRegisteredRawInputDevices(nullptr, &count, sizeof(RAWINPUTDEVICE));
        QList<RAWINPUTDEVICE> devices(count);
        if (count == 0
            || GetRegisteredRawInputDevices(devices.data(), &count, sizeof(RAWINPUTDEVICE))
                == UINT(-1))
            return std::nullopt;
        for (const RAWINPUTDEVICE &device : std::as_const(devices)) {
            if (device.usUsagePage == kGenericDesktop && device.usUsage == kMouse)
                return device;
        }
        return std::nullopt;
    }

    std::optional<RAWINPUTDEVICE> m_previous;
    bool m_started = false;
};

// Windows puts the input and the loss of the focus that it causes into one queue,
// in this order. Qt does not keep it: the picker learns of the loss before the key.
// So the input is read here, and reported when the picker is about to need it.
class WindowsDesktopWatch final : public QObject,
                                  public QAbstractNativeEventFilter,
                                  public DesktopWatch
{
public:
    explicit WindowsDesktopWatch(std::function<void(DesktopEvent)> report)
        : m_report(std::move(report))
    {
        WNDCLASSW type = {};
        type.lpfnWndProc = receiveInput;
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = L"LuchDesktopWatch";
        RegisterClassW(&type); // fails if it exists, which is as good
        m_receiver = CreateWindowExW(0, type.lpszClassName, nullptr, 0, 0, 0, 0, 0,
                                     HWND_MESSAGE, nullptr, type.hInstance, nullptr);
        SetWindowLongPtrW(m_receiver, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        m_hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                 receiveFront, 0, 0, WINEVENT_OUTOFCONTEXT);
        s_watches.insert(m_hook, this);
        qApp->installEventFilter(this);
        qApp->installNativeEventFilter(this);
    }

    ~WindowsDesktopWatch() override
    {
        s_watches.remove(m_hook);
        UnhookWinEvent(m_hook);
        m_mouse.stop();
        DestroyWindow(m_receiver);
    }

    bool start() { return m_hook && m_receiver && m_mouse.start(m_receiver); }

private:
    // Before Qt handles the message.
    bool nativeEventFilter(const QByteArray &, void *data, qintptr *) override
    {
        const auto &message = *static_cast<const MSG *>(data);
        if (message.message == WM_ACTIVATE && LOWORD(message.wParam) != WA_INACTIVE)
            m_lastInput = DesktopEvent::PickerInput; // earlier input does not count
        else if (const auto input = classifyPickerMessage(message.message, message.wParam))
            m_lastInput = *input;
        return false;
    }

    // Before the picker handles the event.
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::WindowDeactivate && watched->isWindowType())
            reportLastInput();
        return QObject::eventFilter(watched, event);
    }

    void reportLastInput()
    {
        // Nothing promises that raw input is as early as the rest.
        MSG message;
        while (PeekMessageW(&message, m_receiver, WM_INPUT, WM_INPUT, PM_REMOVE | PM_QS_INPUT))
            DispatchMessageW(&message);
        m_report(m_lastInput);
    }

    void onMouse(HRAWINPUT handle, bool pickerHadFront)
    {
        RAWINPUT input;
        UINT size = sizeof input;
        if (GetRawInputData(handle, RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER)) == UINT(-1)
            || input.header.dwType != RIM_TYPEMOUSE
            || !isMousePress(input.data.mouse.usButtonFlags))
            return;
        const DWORD at = GetMessagePos(); // where the pointer was, not where it is
        const HWND window = WindowFromPoint({GET_X_LPARAM(at), GET_Y_LPARAM(at)});
        if (const auto press = classifyMousePress(belongsToLuch(window), pickerHadFront))
            m_lastInput = *press;
    }

    void onFront(HWND window)
    {
        if (!m_front.lostToOtherApp(belongsToLuch(window), belongsToLuch(GetForegroundWindow())))
            return;
        reportLastInput();
        m_report(DesktopEvent::OtherAppActivated);
    }

    static LRESULT CALLBACK receiveInput(HWND window, UINT message, WPARAM code, LPARAM data)
    {
        auto *watch = reinterpret_cast<WindowsDesktopWatch *>(
            GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_INPUT && watch)
            watch->onMouse(reinterpret_cast<HRAWINPUT>(data),
                           GET_RAWINPUT_CODE_WPARAM(code) == RIM_INPUT);
        return DefWindowProcW(window, message, code, data); // also frees the input
    }

    static void CALLBACK receiveFront(HWINEVENTHOOK hook, DWORD, HWND window, LONG, LONG,
                                      DWORD, DWORD)
    {
        if (WindowsDesktopWatch *watch = s_watches.value(hook))
            watch->onFront(window);
    }

    static inline QHash<HWINEVENTHOOK, WindowsDesktopWatch *> s_watches;

    std::function<void(DesktopEvent)> m_report;
    DesktopEvent m_lastInput = DesktopEvent::PickerInput; // while it had the front
    FrontReports m_front;
    RawMouse m_mouse;
    HWND m_receiver = nullptr;
    HWINEVENTHOOK m_hook = nullptr;
};

} // namespace

std::unique_ptr<DesktopWatch> Platform::watchDesktop(std::function<void(DesktopEvent)> report)
{
    if (QGuiApplication::platformName() != QStringLiteral("windows"))
        return nullptr;
    auto watch = std::make_unique<WindowsDesktopWatch>(std::move(report));
    if (!watch->start()) {
        qWarning("luch: cannot watch the mouse; the picker closes when it loses the focus");
        return nullptr;
    }
    return watch;
}

} // namespace Luch
