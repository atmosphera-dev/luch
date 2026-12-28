#pragma once

#include <QString>

class QLockFile;

// What the running processes of one user share.
namespace Luch::Platform {

// The local socket on which the owner of the picker takes links.
QString channelName();
// What the names of all sockets of this user begin with.
QString channelBase();

// The lock file that belongs to name.
QString lockPath(const QString &name);
// The same as tryLock(), but not misled by a lock that is just being removed.
bool takeLock(QLockFile &lock, int waitMs);

} // namespace Luch::Platform
