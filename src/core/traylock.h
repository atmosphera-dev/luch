#pragma once

#include <QString>

class QLockFile;

namespace Luch {

QString trayLockPath();

// False if another tray holds the lock. A lock left behind by a crash does not
// count, and neither does a place where no lock can be written.
bool claimTray(QLockFile &lock);

} // namespace Luch
