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

void PickerWindow::setFocusLossAnswer(std::function<FocusLoss()> answer)
{
    m_focusLossAnswer = std::move(answer);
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
    if (m_shown)
        Platform::showPickerWindow(m_window);
}

void PickerWindow::dismiss()
{
    if (!m_shown)
        return;
    hide();
    Q_EMIT dismissed();
}

// A click outside, on the Dock, or Cmd+Tab never reaches the picker, but the
// system counts it. A browser that comes to the front leaves the count alone.
bool PickerWindow::userTookFocus() const
{
    const auto inputs = Platform::userInputCount();
    return !inputs || inputs != m_seenInputs;
}

void PickerWindow::onFocusLost()
{
    const FocusLoss answer = userTookFocus() || !m_focusLossAnswer
        ? FocusLoss::Dismiss
        : m_focusLossAnswer();
    switch (answer) {
    case FocusLoss::Dismiss:
        dismiss();
        break;
    case FocusLoss::Ignore:
        break;
    case FocusLoss::TakeBack:
        // Later: the system is still handing the focus over.
        QMetaObject::invokeMethod(this, &PickerWindow::restore, Qt::QueuedConnection);
        break;
    }
}

bool PickerWindow::eventFilter(QObject *watched, QEvent *event)
{
    // Focus events can still arrive for a surface that is already gone.
    if (watched == m_window && m_shown) {
        switch (event->type()) {
        case QEvent::WindowActivate:
            m_wasActive = true;
            m_seenInputs = Platform::userInputCount();
            break;
        case QEvent::KeyPress:
        case QEvent::MouseButtonPress:
            m_seenInputs = Platform::userInputCount();
            break;
        case QEvent::WindowDeactivate:
            if (std::exchange(m_wasActive, false))
                onFocusLost();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

} // namespace Luch
