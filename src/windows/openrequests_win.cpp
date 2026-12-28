#include "openrequests.h"

#include "commandline_win.h"
#include "platform.h"
#include "registration_win.h"
#include "runningtray_win.h"

#include <QCoreApplication>
#include <QDebug>
#include <QLocalServer>

#include <cstdlib>

namespace Luch {

namespace {

// Enough for a tray that is just starting. Nobody wants to wait longer for a
// window, and after it the second start shows one itself.
constexpr int kTrayAnswerMs = 5000;

class WindowsOpenRequests final : public OpenRequests
{
public:
    LaunchReason launchReason() override
    {
        return Platform::startMayBecomeTray() ? LaunchReason::AppOpened : LaunchReason::Shell;
    }

    RunningTray openRunningTray(const std::function<bool()> &takeItsPlace) override
    {
        return Luch::openRunningTray(takeItsPlace, kTrayAnswerMs);
    }

    // Only the tray does this, so that opening a link never changes the registry.
    void trayStarted() override
    {
        // Later: the second start waits for the answer, and not for the window, which
        // it would show itself if that took too long.
        m_channel = listenAsTray([this] {
            QMetaObject::invokeMethod(this, &OpenRequests::openedAgain, Qt::QueuedConnection);
        });
        // Before the lock is free: the next tray must not share the pipe with us,
        // and whoever asks now has to become it.
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { m_channel.reset(); });
        const QString error = registerProgram(registryRoot(), ownProgram());
        if (!error.isEmpty())
            qWarning().noquote() << "luch: could not register as a browser:" << error;
        // The tray outlives the terminal it was started from.
        leaveConsole();
    }

private:
    std::unique_ptr<QLocalServer> m_channel;
};

} // namespace

void Platform::preAppInit() {}

// From Explorer and from a terminal alike: Luch without arguments is the app.
bool Platform::startMayBecomeTray()
{
    return __argc < 2;
}

std::unique_ptr<OpenRequests> Platform::createOpenRequests(QCoreApplication &)
{
    return std::make_unique<WindowsOpenRequests>();
}

} // namespace Luch
