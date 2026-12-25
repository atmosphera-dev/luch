#include "listsdir.h"

#include "bundlepaths.h"

namespace Luch::Platform {

QString installedListsDir()
{
    return bundleContents().filePath(QStringLiteral("Resources/lists"));
}

} // namespace Luch::Platform
