#pragma once

#include "launcherbackend.h"

namespace Luch {

// Lets other programs bring their windows to the front, which Windows otherwise
// allows only the one that the user is working with.
void letOthersComeUp();

class WindowsLauncherBackend final : public LauncherBackend
{
public:
    // letBrowserComeUp is called before a launch that may take the focus.
    explicit WindowsLauncherBackend(std::function<void()> letBrowserComeUp = letOthersComeUp);

    bool isApplication(const QString &exec) const override;
    void open(const LaunchRequest &request, const QString &token, Done done) override;
    void persistClipboard(const QString &text) override;

private:
    std::function<void()> m_letBrowserComeUp;
};

} // namespace Luch
