#include "registration_win.h"

#include "commandline_win.h"

#include <QDir>

namespace Luch {

QString commandForLinks(const QString &executable)
{
    // No quotes around %1: a link could contain one and would end them.
    return QLatin1Char('"') + QDir::toNativeSeparators(executable)
        + QStringLiteral("\" ") + kSingleArgument.toString() + QStringLiteral(" %1");
}

} // namespace Luch
