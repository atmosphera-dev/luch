#pragma once

#include <QObject>

#include "chromiumtransport.h"
#include "dbustransport.h"
#include "launchroute.h"
#include "transport.h"

namespace Luch {

// Picks the one way a request can reach its browser, if there is any.
class LinuxTransport final : public QObject, public Transport
{
    Q_OBJECT

public:
    void open(const LaunchRequest &request, const QString &token,
              DeliveryCallback done) override;

    // Test seams: a stand-in for /usr, /opt and /etc, and how long a
    // Chromium browser may take to answer.
    void setTrustedLayout(const TrustedLayout &layout);
    void setChromiumReplyTimeout(int milliseconds);

private:
    DbusTransport m_dbusTransport;
    ChromiumTransport m_chromiumTransport;
    TrustedLayout m_trustedLayout;
};

} // namespace Luch
