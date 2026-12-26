#pragma once

#include "desktopwatch.h"

#include <optional>

namespace Luch {

// What an event of the picker says. The picker sees Command go down but never
// the Tab of Cmd+Tab; in a shortcut of its own the key follows.
std::optional<DesktopEvent> classifyPickerInput(bool modifiersChanged, bool commandWasDown,
                                             bool commandIsDown);

} // namespace Luch
