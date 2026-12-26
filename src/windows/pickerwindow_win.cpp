#include "centeredwindow.h"
#include "platform.h"

#include <QGuiApplication>
#include <QQuickWindow>

#include <qt_windows.h>

namespace Luch::Platform {

void configurePickerWindow(QQuickWindow *window)
{
    // A tool window has no taskbar button and is not in Alt+Tab. Unlike a popup
    // it can have the focus.
    window->setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                     | Qt::NoDropShadowWindowHint);
    // The picker is laid out after it is shown and grows with its details panel.
    keepCentered(*window);
}

void showPickerWindow(QQuickWindow *window)
{
    if (!window->isVisible())
        centerOnCursorScreen(*window);
    window->show(); // a tool window is shown without the focus
    if (QGuiApplication::platformName() != QStringLiteral("windows"))
        return;

    // Windows can refuse. The picker then stays on top, and a click gives it the
    // focus. Asking for the front without the right to it would make the window the
    // active one of this process alone, which Qt takes for the focus. Only a process
    // that has the right can give it, so this finds out.
    window->raise();
    if (AllowSetForegroundWindow(GetCurrentProcessId()))
        SetForegroundWindow(reinterpret_cast<HWND>(window->winId()));
}

// Not watched yet, so every loss of the focus closes the picker.
std::unique_ptr<DesktopWatch> watchDesktop(std::function<void(DesktopEvent)>)
{
    return nullptr;
}

} // namespace Luch::Platform
