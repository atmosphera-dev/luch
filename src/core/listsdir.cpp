#include "listsdir.h"

#include <QDir>
#include <QStandardPaths>

namespace Luch {

QString listsDir()
{
    const QString envDir = qEnvironmentVariable("LUCH_LISTS_DIR");
    if (!envDir.isEmpty())
        return envDir;

    const QString userDir =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/luch/lists");
    return QDir(userDir).exists() ? userDir
                                  : QStringLiteral(LUCH_INSTALLED_LISTS_DIR);
}

} // namespace Luch
