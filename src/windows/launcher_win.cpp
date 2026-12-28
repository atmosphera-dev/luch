#include "launcher_win.h"

#include "emptyfocustoken.h"
#include "launchrequest.h"
#include "platform.h"
#include "program_win.h"

#include <QClipboard>
#include <QDeadlineTimer>
#include <QGuiApplication>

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

// Until now the clipboard only knows that it can ask this process for the text, or
// not even that: Qt gives up if another program has it open for a moment.
bool WindowsLauncherBackend::persistClipboard(const QString &text)
{
    if (QGuiApplication::platformName() != QStringLiteral("windows"))
        return true;
    QClipboard *const clipboard = QGuiApplication::clipboard();
    bool taken = clipboard->ownsClipboard();
    // The clipboard history of Windows asks for the text, and keeps the clipboard open
    // until this thread has answered. So the wait has to let the answer through.
    HANDLE never = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    const QDeadlineTimer limit(2000);
    while (!taken || OleFlushClipboard() == CLIPBRD_E_CANT_OPEN) {
        if (limit.hasExpired())
            break;
        DWORD index = 0;
        CoWaitForMultipleHandles(COWAIT_DEFAULT, 20, 1, &never, &index);
        if (!taken) {
            clipboard->setText(text);
            taken = clipboard->ownsClipboard();
        }
    }
    CloseHandle(never);
    return taken;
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
