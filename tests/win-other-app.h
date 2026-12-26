#pragma once

#include <QPoint>
#include <QString>

#include <qt_windows.h>

#include <string>
#include <vector>

// Another app with a window, in a process of its own: the test program itself,
// started with kSwitch. It does what it is told by a message. It also makes the
// input of the user: Windows lets the process that makes it take the front, so
// that must not be the one that is tested.
namespace OtherApp {

inline constexpr char kSwitch[] = "--other-app";
inline constexpr wchar_t kClass[] = L"LuchTestOtherApp";

enum Request : UINT {
    ComeToFront = WM_APP, // answers whether Windows allowed it
    LetIntoFront,         // this process may take the front, as after a click on a link
    KeepRightToFront,     // which it was given, as a running Chrome does
    KeepFront,            // nobody else may, until the user does something
    OpenLink,             // starts Luch with this link, answers with its process
    Click,                // the left button at x, y
    Type,                 // one key, or a second one while the first is down
};

inline bool click(int x, int y)
{
    INPUT press = {};
    press.type = INPUT_MOUSE;
    press.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    INPUT release = press;
    release.mi.dwFlags = MOUSEEVENTF_LEFTUP;
    INPUT inputs[] = {press, release};
    return SetCursorPos(x, y) && SendInput(2, inputs, sizeof(INPUT)) == 2;
}

inline bool type(WORD first, WORD second)
{
    std::vector<INPUT> inputs;
    const auto add = [&inputs](WORD key, DWORD flags) {
        if (key == 0)
            return;
        INPUT input = {};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = key;
        input.ki.dwFlags = flags;
        inputs.push_back(input);
    };
    add(first, 0);
    add(second, 0);
    add(second, KEYEVENTF_KEYUP);
    add(first, KEYEVENTF_KEYUP);
    return SendInput(UINT(inputs.size()), inputs.data(), sizeof(INPUT)) == inputs.size();
}

inline DWORD openLink(WPARAM number)
{
    std::wstring command = L"\"" + qEnvironmentVariable("LUCH_TEST_EXECUTABLE").toStdWString()
        + L"\" --single-argument https://link.test/" + std::to_wstring(number);
    STARTUPINFOW startup = {sizeof startup};
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                        &startup, &process))
        return 0;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return process.dwProcessId;
}

inline LRESULT CALLBACK answer(HWND window, UINT message, WPARAM first, LPARAM second)
{
    switch (message) {
    case ComeToFront:
        return SetForegroundWindow(window);
    case LetIntoFront:
        return AllowSetForegroundWindow(DWORD(first));
    case KeepRightToFront:
        return AllowSetForegroundWindow(GetCurrentProcessId());
    case KeepFront:
        return LockSetForegroundWindow(LSFW_LOCK);
    case OpenLink:
        return openLink(first);
    case Click:
        return click(int(first), int(second));
    case Type:
        return type(WORD(first), WORD(second));
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, first, second);
}

inline int run()
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW type = {};
    type.lpfnWndProc = answer;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = kClass;
    type.hbrBackground = CreateSolidBrush(RGB(40, 160, 90));
    type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // the arrow
    RegisterClassW(&type);
    // Behind the picker and around it.
    const int width = GetSystemMetrics(SM_CXSCREEN) - 40;
    const int height = GetSystemMetrics(SM_CYSCREEN) - 100;
    const HWND window = CreateWindowExW(0, kClass, L"Another app",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE, 20, 20, width, height, nullptr, nullptr,
        type.hInstance, nullptr);
    if (!window)
        return 1;
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}

} // namespace OtherApp
