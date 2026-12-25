#pragma once

#include "desktopwatch.h"

#include <QRect>

#include <optional>

namespace Luch {

// Top left corner of a window of this size in the middle of the screen.
QPoint centeredPosition(const QRect &screen, const QSize &window);

// What an event of the picker says. The picker sees Command go down but never
// the Tab of Cmd+Tab; in a shortcut of its own the key follows.
std::optional<DesktopEvent> classifyPickerInput(bool modifiersChanged, bool commandWasDown,
                                             bool commandIsDown);

} // namespace Luch
