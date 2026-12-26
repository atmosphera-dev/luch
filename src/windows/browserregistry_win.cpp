#include "platform.h"

namespace Luch::Platform {

// Installed browsers are not found yet. Those in config.json are shown.
QList<BrowserEntry> scanBrowsers(const QStringList &)
{
    return {};
}

} // namespace Luch::Platform
