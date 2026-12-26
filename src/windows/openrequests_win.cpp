#include "openrequests.h"
#include "platform.h"
#include "registration_win.h"

#include <QDebug>

namespace Luch {

namespace {

class WindowsOpenRequests final : public OpenRequests
{
public:
    // Only the tray does this, so that opening a link never changes the registry.
    void trayStarted() override
    {
        const QString error = registerProgram(registryRoot(), ownProgram());
        if (!error.isEmpty())
            qWarning().noquote() << "luch: could not register as a browser:" << error;
    }
};

} // namespace

void Platform::preAppInit() {}

// A start without arguments shows the help for now, and a second tray only says
// that one is running.
bool Platform::startMayBecomeTray()
{
    return false;
}

std::unique_ptr<OpenRequests> Platform::createOpenRequests(QCoreApplication &)
{
    return std::make_unique<WindowsOpenRequests>();
}

} // namespace Luch
