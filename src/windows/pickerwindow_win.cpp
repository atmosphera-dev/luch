#include "platform.h"

#include <QGuiApplication>
#include <QQuickWindow>

namespace Luch::Platform {

// Windows places the picker and gives it a taskbar button for now.
void configurePickerWindow(QQuickWindow *window)
{
    window->setFlags(window->flags() | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
}

void showPickerWindow(QQuickWindow *window)
{
    window->show();
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        window->raise();
        window->requestActivate();
    }
}

// Not watched yet, so every loss of the focus closes the picker.
std::unique_ptr<DesktopWatch> watchDesktop(std::function<void(DesktopEvent)>)
{
    return nullptr;
}

} // namespace Luch::Platform
