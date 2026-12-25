#pragma once

#include "openrequests.h"

namespace Luch {

// What a start without arguments turns into.
enum class StartMode { Help, Tray, Picker };
StartMode startMode(LaunchReason reason);

} // namespace Luch
