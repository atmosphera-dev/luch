#include "platform.h"

#include <LayerShellQt/Window>
#include <QQuickWindow>

namespace Luch::Platform {

void configurePickerWindow(QQuickWindow *window)
{
    auto *layer = LayerShellQt::Window::get(window);
    layer->setLayer(LayerShellQt::Window::LayerOverlay);
    layer->setAnchors({});
    layer->setKeyboardInteractivity(
        LayerShellQt::Window::KeyboardInteractivityExclusive);
    layer->setScope(QStringLiteral("luch-picker"));
}

void showPickerWindow(QQuickWindow *window)
{
    window->show();
}

void reclaimFront() {}

std::unique_ptr<DesktopWatch> watchDesktop(std::function<void(DesktopEvent)>)
{
    return nullptr;
}

} // namespace Luch::Platform
