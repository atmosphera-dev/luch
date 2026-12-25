#pragma once

#include <QObject>

#include <functional>
#include <utility>

namespace Luch {

// How a transport reports its result: true when the running browser took the
// request. It is called exactly once, on the thread that started the transport
// and never from inside the starting call. A transport that is destroyed first
// does not call.
using DeliveryCallback = std::function<void(bool accepted)>;

// For a transport that knows at once that it cannot deliver.
inline void declineLater(QObject *transport, DeliveryCallback done)
{
    QMetaObject::invokeMethod(
        transport, [done = std::move(done)] { done(false); },
        Qt::QueuedConnection);
}

} // namespace Luch
