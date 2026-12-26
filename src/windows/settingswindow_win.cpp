#include "platform.h"

#include <QGuiApplication>
#include <QQuickWindow>

namespace Luch::Platform {

void activateSettingsWindow(QQuickWindow *window)
{
    if (QGuiApplication::platformName() != QStringLiteral("windows"))
        return;
    window->raise();
    window->requestActivate();
}

} // namespace Luch::Platform
