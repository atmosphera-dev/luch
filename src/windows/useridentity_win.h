#pragma once

#include <QString>

namespace Luch {

// The user (as a SID) that a process runs as, or "" if we may not know.
QString userOfProcess(quint32 processId);

// The user (as a SID) that a pipe belongs to, or "" if we may not know. Nobody can
// make a pipe that belongs to another user.
QString ownerOfPipe(void *pipe);

QString ownUser();
quint32 ownSession();
// Whether this process has the rights of an administrator.
bool isElevated();

} // namespace Luch
