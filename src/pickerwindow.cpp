#include "pickerwindow.h"

#include <LayerShellQt/Window>
#include <QEvent>
#include <QQuickWindow>

namespace Luch {

PickerWindow::PickerWindow(QQuickWindow *window, QObject *parent)
    : QObject(parent)
    , m_window(window)
{
    Q_ASSERT(window);
    configureLayerShell();
    window->installEventFilter(this);
    connect(window, &QQuickWindow::closing, this, &PickerWindow::dismiss);
}

void PickerWindow::configureLayerShell()
{
    auto *layer = LayerShellQt::Window::get(m_window);
    layer->setLayer(LayerShellQt::Window::LayerOverlay);
    layer->setAnchors({});
    layer->setKeyboardInteractivity(
        LayerShellQt::Window::KeyboardInteractivityExclusive);
    layer->setScope(QStringLiteral("luch-picker"));
}

void PickerWindow::show()
{
    if (m_shown)
        return;
    m_shown = true;
    m_wasActive = false;
    m_window->show();
}

void PickerWindow::hide()
{
    if (!m_shown)
        return;
    m_shown = false;
    m_wasActive = false;
    // Not QWindow::hide(): Qt Wayland keeps the surface and its focus then, so
    // a quick reopen gets no WindowActivate and could never be dismissed by
    // focus loss. destroy() is what close() does; show() creates a new surface.
    m_window->destroy();
}

void PickerWindow::dismiss()
{
    if (!m_shown)
        return;
    hide();
    Q_EMIT dismissed();
}

bool PickerWindow::eventFilter(QObject *watched, QEvent *event)
{
    // Focus events can still arrive for a surface that is already gone.
    if (watched == m_window && m_shown) {
        switch (event->type()) {
        case QEvent::WindowActivate:
            m_wasActive = true;
            break;
        case QEvent::WindowDeactivate:
            if (m_wasActive)
                dismiss();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

} // namespace Luch
