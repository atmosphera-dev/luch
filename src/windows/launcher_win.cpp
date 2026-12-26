#include "platform.h"

#include "emptyfocustoken.h"
#include "launcherbackend.h"
#include "launchrequest.h"
#include "program_win.h"

namespace Luch::Platform {

namespace {

class WindowsLauncherBackend final : public LauncherBackend
{
public:
    bool isApplication(const QString &exec) const override { return isProgram(exec); }

    void open(const LaunchRequest &request, const QString &, Done done) override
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
        openCommand(command, done);
    }

    // Left to Qt for now.
    void persistClipboard(const QString &) override {}
};

} // namespace

// Windows has no focus tokens.
std::unique_ptr<FocusTokenRequester> createFocusTokenRequester()
{
    return std::make_unique<EmptyFocusTokenRequester>();
}

std::unique_ptr<LauncherBackend> createLauncherBackend()
{
    return std::make_unique<WindowsLauncherBackend>();
}

} // namespace Luch::Platform
