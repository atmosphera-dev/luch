#include "transport_linux.h"

#include <utility>

namespace Luch {

void LinuxTransport::setTrustedLayout(const TrustedLayout &layout)
{
    m_trustedLayout = layout;
}

void LinuxTransport::setChromiumReplyTimeout(int milliseconds)
{
    m_chromiumTransport.setReplyTimeout(milliseconds);
}

void LinuxTransport::open(const LaunchRequest &request, const QString &token,
                          DeliveryCallback done)
{
    const LaunchRoute route = routeRequest(request, m_trustedLayout);
    switch (route.kind) {
    case LaunchRoute::Command:
        declineLater(this, std::move(done));
        break;
    case LaunchRoute::Mozilla:
        m_dbusTransport.openMozilla(request, route.mozillaApplication,
                                    route.mozillaBusName, token,
                                    std::move(done));
        break;
    case LaunchRoute::UriOnly:
        m_dbusTransport.openUri(request, token, std::move(done));
        break;
    case LaunchRoute::Chromium:
        m_chromiumTransport.open(route.chromiumDirectory,
                                 request.workingDirectory,
                                 chromiumArguments(request, token),
                                 std::move(done));
        break;
    }
}

} // namespace Luch
