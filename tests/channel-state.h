#pragma once

#include <QFile>

#ifdef Q_OS_WIN
#    include <qt_windows.h>
#endif

// Whether a server is there, also one that nobody can connect to any more.
inline bool channelExists(const QString &name)
{
#ifdef Q_OS_WIN
    const std::wstring pipe = (QStringLiteral("\\\\.\\pipe\\") + name).toStdWString();
    return WaitNamedPipeW(pipe.c_str(), 1) || GetLastError() != ERROR_FILE_NOT_FOUND;
#else
    return QFile::exists(name);
#endif
}
