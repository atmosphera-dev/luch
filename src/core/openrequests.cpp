#include "openrequests.h"

#include <QEventLoop>
#include <QScopedValueRollback>

namespace Luch {

QString OpenRequests::takeNext()
{
    return hasPending() ? m_pending.dequeue() : QString();
}

QString OpenRequests::waitForFirst()
{
    if (!hasPending()) {
        QEventLoop waiting;
        connect(this, &OpenRequests::requestBuffered, &waiting, &QEventLoop::quit);
        waiting.exec();
    }
    return takeNext();
}

void OpenRequests::submit(const QString &target)
{
    if (target.isEmpty())
        return;
    m_pending.enqueue(target);
    Q_EMIT requestBuffered();
    deliver();
}

void OpenRequests::beginDelivery()
{
    m_ready = true;
    deliver();
}

void OpenRequests::deliver()
{
    if (!m_ready || m_draining)
        return;
    QScopedValueRollback draining(m_draining, true);
    while (hasPending())
        Q_EMIT targetArrived(takeNext());
}

bool relayOpenRequest(const QString &executable, const QString &target,
                      const PickerStarter &start)
{
    return start(executable, {target});
}

} // namespace Luch
