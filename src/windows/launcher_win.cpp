#include "launcher_win.h"

#include "emptyfocustoken.h"
#include "launchrequest.h"
#include "platform.h"
#include "program_win.h"

#include <qt_windows.h>

#include <ole2.h>

#include <utility>

namespace Luch {

void letOthersComeUp()
{
    // Naming the browser would take the right away from the picker, which needs it
    // again for the next link.
    AllowSetForegroundWindow(ASFW_ANY);
}

WindowsLauncherBackend::WindowsLauncherBackend(std::function<void()> letBrowserComeUp)
    : m_letBrowserComeUp(std::move(letBrowserComeUp))
{
}

bool WindowsLauncherBackend::isApplication(const QString &exec) const
{
    return isProgram(exec);
}

void WindowsLauncherBackend::open(const LaunchRequest &request, const QString &, Done done)
{
    // Looked up here, so that Windows starts the file that was checked.
    LaunchRequest command = request;
    command.program = findProgram(request.program);
    const bool found = !command.program.isEmpty();
    const QString refusal = reasonToRefuse(found ? command.program : request.program);
    if (!refusal.isEmpty()) {
        done(false, refusal);
        return;
    }
    if (!found) {
        done(false, QStringLiteral("Failed to start %1").arg(request.program));
        return;
    }
    if (request.activate)
        m_letBrowserComeUp();
    openCommand(command, done);
}

// Until now the clipboard only knows that it can ask this process for the text.
// If another program is using the clipboard, Qt does the same when Luch ends.
void WindowsLauncherBackend::persistClipboard(const QString &)
{
    OleFlushClipboard();
}

namespace Platform {

// Windows has no focus tokens.
std::unique_ptr<FocusTokenRequester> createFocusTokenRequester()
{
    return std::make_unique<EmptyFocusTokenRequester>();
}

std::unique_ptr<LauncherBackend> createLauncherBackend()
{
    return std::make_unique<WindowsLauncherBackend>();
}

} // namespace Platform
} // namespace Luch
