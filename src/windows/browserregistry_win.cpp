#include "platform.h"

#include "installedbrowsers_win.h"

#include <QCoreApplication>

namespace Luch::Platform {

QList<BrowserEntry> scanBrowsers(const QStringList &mimeMatches)
{
    // A browser registers for one user or for all, and may be a 32-bit program.
    const QString path = QStringLiteral("Software\\Clients\\StartMenuInternet");
    return readBrowsers({{HKEY_CURRENT_USER, path},
                         {HKEY_LOCAL_MACHINE, path, KEY_WOW64_64KEY},
                         {HKEY_LOCAL_MACHINE, path, KEY_WOW64_32KEY}},
                        mimeMatches, QCoreApplication::applicationFilePath());
}

} // namespace Luch::Platform
