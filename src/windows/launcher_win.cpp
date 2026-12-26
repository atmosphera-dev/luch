#include "platform.h"

#include "emptyfocustoken.h"
#include "launcherbackend.h"
#include "launchrequest.h"

#include <QFileInfo>

namespace Luch::Platform {

namespace {

class WindowsLauncherBackend final : public LauncherBackend
{
public:
    bool isApplication(const QString &exec) const override
    {
        const QFileInfo info(exec);
        return info.isAbsolute() && info.isFile()
            && info.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) == 0;
    }

    void open(const LaunchRequest &request, const QString &, Done done) override
    {
        openCommand(request, done);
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
