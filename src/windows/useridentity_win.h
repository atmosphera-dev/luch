#pragma once

#include <QString>

namespace Luch {

// The user (as a SID) that a process runs as, or "" if we may not know.
QString userOfProcess(quint32 processId);

QString ownUser();
quint32 ownSession();

} // namespace Luch
