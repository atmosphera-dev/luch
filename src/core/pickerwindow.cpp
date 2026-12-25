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
    connect(window, &QQuickWindow::closing, this, [this] {
        Q_EMIT dismissed(1);
    });
}

void PickerWindow::setKeepOpenOnDeactivate(std::function<bool()> predicate)
{
    m_keepOpenOnDeactivate = std::move(predicate);
}

void PickerWindow::restore()
{
    m_wasActive = false;
    Platform::showPickerWindow(m_window);
}

bool PickerWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window) {
        switch (event->type()) {
        case QEvent::WindowActivate:
            m_wasActive = true;
            break;
        case QEvent::WindowDeactivate:
            if (m_wasActive && !(m_keepOpenOnDeactivate && m_keepOpenOnDeactivate()))
                m_window->close();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

} // namespace Luch
