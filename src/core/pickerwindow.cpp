#include "pickerwindow.h"

#include "platform.h"

#include <QEvent>
#include <QQuickWindow>

#include <utility>

namespace Luch {

PickerWindow::PickerWindow(QQuickWindow *window, QObject *parent)
    : QObject(parent)
    , m_window(window)
{
    Q_ASSERT(window);
    Platform::configurePickerWindow(window);
    window->installEventFilter(this);
    connect(window, &QQuickWindow::closing, this, &PickerWindow::dismiss);
}

void PickerWindow::setKeepOpenOnDeactivate(std::function<bool()> predicate)
{
    m_keepOpenOnDeactivate = std::move(predicate);
}

void PickerWindow::show()
{
    if (m_shown)
        return;
    m_shown = true;
    m_wasActive = false;
    Platform::showPickerWindow(m_window);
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

void PickerWindow::restore()
{
    if (!m_shown)
        return;
    m_wasActive = false;
    Platform::showPickerWindow(m_window);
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
            if (m_wasActive
                && !(m_keepOpenOnDeactivate && m_keepOpenOnDeactivate()))
                dismiss();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

} // namespace Luch
