#pragma once

#include <QFile>

// Whether a server is there, also one that nobody can connect to any more.
inline bool channelExists(const QString &name)
{
    return QFile::exists(name);
}
