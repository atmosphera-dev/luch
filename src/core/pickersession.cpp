#include "pickersession.h"

#include "launcher.h"
#include "queue.h"

namespace Luch {

PickerSession::PickerSession(TargetQueue *queue, Launcher *launcher,
                             QObject *parent)
    : QObject(parent)
    , m_queue(queue)
    , m_launcher(launcher)
{
    Q_ASSERT(queue);
    Q_ASSERT(launcher);
    // The queue ends every change of its current target with payloadChanged, so
    // the picker is shown only once the new target is fully published.
    connect(queue, &TargetQueue::payloadChanged, this, &PickerSession::update);
    connect(queue, &TargetQueue::targetJoined, this, &PickerSession::onTargetJoined);
    connect(launcher, &Launcher::launched, this, &PickerSession::onLaunched);
    connect(launcher, &Launcher::copied, this, &PickerSession::onCopied);
    connect(launcher, &Launcher::focusMayHaveMoved, this,
            &PickerSession::onFocusMayHaveMoved);
    connect(launcher, &Launcher::idle, this, &PickerSession::update);
}

void PickerSession::start()
{
    m_started = true;
    update();
}

void PickerSession::dismiss()
{
    if (m_done)
        return;
    m_queue->clear();
    update();
}

FocusLoss PickerSession::focusLossAnswer() const
{
    if (m_launcher->hasOutstanding())
        return FocusLoss::Ignore; // its result asks to restore the picker
    return m_openedAny && m_queue->count() > 0 ? FocusLoss::TakeBack
                                               : FocusLoss::Ignore;
}

void PickerSession::onTargetJoined()
{
    if (m_shown)
        Q_EMIT focusWanted();
}

void PickerSession::onLaunched(quint64 identity)
{
    m_handledAny = true;
    // A no-op when the user already dismissed that target.
    m_queue->removeByIdentity(identity);
    update();
}

void PickerSession::onCopied()
{
    m_handledAny = true;
    m_queue->removeCurrent();
    update();
}

void PickerSession::onFocusMayHaveMoved()
{
    m_openedAny = true;
    if (m_shown)
        Q_EMIT restoreRequested();
}

void PickerSession::update()
{
    if (!m_started || m_done)
        return;
    const bool wanted = m_queue->count() > 0;
    if (wanted != m_shown) {
        m_shown = wanted;
        if (wanted)
            Q_EMIT showRequested();
        else
            Q_EMIT hideRequested();
    }
    if (m_done || m_queue->count() > 0 || m_launcher->isBusy())
        return;
    m_done = true;
    Q_EMIT finished(m_handledAny ? 0 : 1);
}

} // namespace Luch
