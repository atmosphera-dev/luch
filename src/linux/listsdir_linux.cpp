#include "listsdir.h"

namespace Luch::Platform {

QString installedListsDir()
{
    return QStringLiteral(LUCH_INSTALLED_LISTS_DIR);
}

} // namespace Luch::Platform
