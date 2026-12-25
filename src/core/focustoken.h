#pragma once

#include <QObject>
#include <QString>

class QWindow;

namespace Luch {

// Asks the platform for the right to give another application the focus, one
// request at a time.
class FocusTokenRequester : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // Exactly one of tokenReady/failed answers each serial, possibly before
    // this returns, unless cancel() or a newer request retires it first.
    virtual void requestToken(quint64 serial, QWindow *window,
                              const QString &appId = QString()) = 0;
    // Retires the pending request without a signal.
    virtual void cancel() = 0;

Q_SIGNALS:
    void tokenReady(quint64 serial, const QString &token);
    void failed(quint64 serial);
};

} // namespace Luch
