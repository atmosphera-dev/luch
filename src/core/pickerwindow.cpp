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
    m_watch = Platform::watchDesktop(
        [this](DesktopEvent event) { onDesktopEvent(event); });
    window->installEventFilter(this);
    connect(window, &QQuickWindow::closing, this, &PickerWindow::dismiss);
}

PickerWindow::~PickerWindow() = default;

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
    m_takingBack = false;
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
    Platform::reclaimFront();
    askForFocus();
}

void PickerWindow::takeFocus()
{
    if (m_wasActive)
        return;
    m_userLeaving = false; // earlier input does not cause the next loss
    if (m_shown)
        askForFocus();
}

void PickerWindow::askForFocus()
{
    m_takingBack = !m_wasActive;
    Platform::showPickerWindow(m_window);
}

void PickerWindow::dismiss()
{
    if (!m_shown)
        return;
    hide();
    Q_EMIT dismissed();
}

void PickerWindow::onDesktopEvent(DesktopEvent event)
{
    if (event != DesktopEvent::OtherAppActivated) {
        m_userLeaving = event == DesktopEvent::UserLeaving;
        return;
    }
    // The picker had the focus back for so short that its window never became
    // active, so there is no WindowDeactivate either.
    if (m_shown && !m_wasActive && std::exchange(m_takingBack, false))
        onFocusLost();
}

// The input that takes the focus away is reported before the loss. An app that
// comes to the front by itself has none.
bool PickerWindow::userTookFocus() const
{
    return !m_watch || m_userLeaving;
}

void PickerWindow::onFocusLost()
{
    if (userTookFocus() || !m_focusLossAnswer) {
        dismiss();
        return;
    }
    switch (m_focusLossAnswer()) {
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
            m_takingBack = false;
            m_userLeaving = false; // earlier input did not cause the next loss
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
