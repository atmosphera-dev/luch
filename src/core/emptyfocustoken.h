#pragma once

#include "focustoken.h"

#include <QTimer>

namespace Luch {

// For platforms without focus tokens: every request is answered with an empty one.
class EmptyFocusTokenRequester final : public FocusTokenRequester
{
public:
    void requestToken(quint64 serial, QWindow *, const QString &) override
    {
        m_pending = serial;
        QTimer::singleShot(0, this, [this, serial] {
            if (m_pending != serial)
                return;
            m_pending = 0;
            Q_EMIT tokenReady(serial, {});
        });
    }
    void cancel() override { m_pending = 0; }

private:
    quint64 m_pending = 0; // 0 when nothing is pending
};

} // namespace Luch
