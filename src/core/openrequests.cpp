#include "openrequests.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QPointer>
#include <QScopedValueRollback>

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

namespace {

// Two pickers that start at the same time can claim the queue in either order.
// So the links that arrive while one is starting wait until its claim is settled.
class PickerRelay final : public QObject
{
public:
    PickerRelay(const QString &executable, const PickerStarter &start, QObject *parent)
        : QObject(parent)
        , m_executable(executable)
        , m_start(start)
    {
    }

    void add(const QString &target)
    {
        // The system reports each link of a request on its own, so the picker is
        // started once they have all been reported.
        if (m_waiting.isEmpty())
            QMetaObject::invokeMethod(this, [this] { startNext(); }, Qt::QueuedConnection);
        m_waiting.append(target);
    }

    // Without regard to a picker that is starting: at the end a link in the wrong
    // place beats a lost one.
    void startWaiting()
    {
        if (m_waiting.isEmpty())
            return;
        m_starting = true;
        m_start(m_executable, std::exchange(m_waiting, {}),
                [relay = QPointer<PickerRelay>(this)] {
                    if (relay)
                        relay->settled();
                });
    }

private:
    void startNext()
    {
        if (!m_starting)
            startWaiting();
    }

    void settled()
    {
        m_starting = false;
        startNext();
    }

    const QString m_executable;
    const PickerStarter m_start;
    QStringList m_waiting;
    bool m_starting = false;
};

} // namespace

void relayOpenRequests(OpenRequests &requests, QObject &context,
                       const QString &executable, const PickerStarter &start)
{
    auto *const relay = new PickerRelay(executable, start, &context);
    QObject::connect(&requests, &OpenRequests::targetArrived, relay, &PickerRelay::add);
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, relay, &PickerRelay::startWaiting);
}

} // namespace Luch
