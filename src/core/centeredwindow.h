#pragma once

#include <QRect>

class QWindow;

namespace Luch {

// For systems where Luch chooses the place of the picker itself.

// Top left corner of a window of this size in the middle of the screen.
QPoint centeredPosition(const QRect &screen, const QSize &window);

// Moves a window that is not shown yet to the middle of the pointer's screen.
void centerOnCursorScreen(QWindow &window);

// From now on the window stays in the middle of its screen when its size changes.
void keepCentered(QWindow &window);

} // namespace Luch
