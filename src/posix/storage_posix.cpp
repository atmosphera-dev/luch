#include "storage.h"

#include <QFile>

#include <cerrno>
#include <cstring>

#include <sys/stat.h>
#include <unistd.h>

namespace Luch::Platform {

namespace {

QString systemError(int code)
{
    return QString::fromLocal8Bit(std::strerror(code));
}

} // namespace

bool syncFile(QFile &file, QString &error)
{
    if (::fsync(file.handle()) == 0)
        return true;
    error = systemError(errno);
    return false;
}

LinkResult createLink(const QString &from, const QString &to, QString &error)
{
    // Unlike a rename, link() refuses to replace an existing name.
    if (::link(QFile::encodeName(from).constData(), QFile::encodeName(to).constData()) == 0)
        return LinkResult::Created;
    const int code = errno;
    if (code == EEXIST)
        return LinkResult::NameTaken;
    error = systemError(code);
    return LinkResult::Failed;
}

EntryState entryState(const QString &path, QString &error)
{
    struct stat entry;
    if (::lstat(QFile::encodeName(path).constData(), &entry) == 0)
        return EntryState::Present;
    const int code = errno;
    if (code == ENOENT)
        return EntryState::Missing;
    error = systemError(code);
    return EntryState::Unknown;
}

} // namespace Luch::Platform
