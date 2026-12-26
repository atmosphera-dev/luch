#include "storage.h"

#include <QDir>
#include <QFile>

#include <qt_windows.h>

#include <io.h>
#include <system_error>

namespace Luch::Platform {

namespace {

QString systemError(DWORD code)
{
    return QString::fromLocal8Bit(std::system_category().message(int(code)).c_str())
        .trimmed();
}

std::wstring nativePath(const QString &path)
{
    return QDir::toNativeSeparators(path).toStdWString();
}

bool isNameTaken(DWORD code)
{
    return code == ERROR_ALREADY_EXISTS || code == ERROR_FILE_EXISTS;
}

} // namespace

bool syncFile(QFile &file, QString &error)
{
    if (FlushFileBuffers(reinterpret_cast<HANDLE>(_get_osfhandle(file.handle()))))
        return true;
    error = systemError(GetLastError());
    return false;
}

LinkResult createLink(const QString &from, const QString &to, QString &error)
{
    const std::wstring source = nativePath(from);
    const std::wstring name = nativePath(to);
    if (CreateHardLinkW(name.c_str(), source.c_str(), nullptr))
        return LinkResult::Created;
    if (isNameTaken(GetLastError()))
        return LinkResult::NameTaken;
    // Not every file system has hard links. Without MOVEFILE_REPLACE_EXISTING,
    // moving refuses to replace an existing name too.
    if (MoveFileExW(source.c_str(), name.c_str(), MOVEFILE_WRITE_THROUGH))
        return LinkResult::Created;
    const DWORD code = GetLastError();
    if (isNameTaken(code))
        return LinkResult::NameTaken;
    error = systemError(code);
    return LinkResult::Failed;
}

EntryState entryState(const QString &path, QString &error)
{
    // This does not follow links.
    if (GetFileAttributesW(nativePath(path).c_str()) != INVALID_FILE_ATTRIBUTES)
        return EntryState::Present;
    const DWORD code = GetLastError();
    if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND)
        return EntryState::Missing;
    error = systemError(code);
    return EntryState::Unknown;
}

} // namespace Luch::Platform
