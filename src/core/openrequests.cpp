#include "openrequests.h"

#include <QEventLoop>
#include <QScopedValueRollback>

#include <memory>
#include <utility>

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

void relayOpenRequests(OpenRequests &requests, QObject &context,
                       const QString &executable, const PickerStarter &start)
{
    const auto together = std::make_shared<QStringList>();
    const auto startPicker = [together, executable, start] {
        if (!start(executable, std::exchange(*together, {})))
            qWarning("luch: could not start the picker for an open request");
    };
    // The system reports each link of a request on its own, so the picker is
    // started once they have all been reported.
    QObject::connect(&requests, &OpenRequests::targetArrived, &context,
                     [&context, together, startPicker](const QString &target) {
                         if (together->isEmpty())
                             QMetaObject::invokeMethod(&context, startPicker,
                                                       Qt::QueuedConnection);
                         together->append(target);
                     });
}

} // namespace Luch
