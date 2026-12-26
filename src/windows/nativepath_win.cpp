#include "nativepath_win.h"

#include <QDir>
#include <QFileInfo>

namespace Luch {

std::wstring nativePath(const QString &path)
{
    const QString prefix = QStringLiteral("\\\\?\\");
    if (path.startsWith(prefix))
        return path.toStdWString();
    // Windows does not resolve "." and ".." behind the prefix.
    const QString absolute = QDir::toNativeSeparators(
        QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
    if (absolute.startsWith(QStringLiteral("\\\\")))
        return (prefix + QStringLiteral("UNC\\") + absolute.sliced(2)).toStdWString();
    return (prefix + absolute).toStdWString();
}

} // namespace Luch
