#pragma once

#include <QRect>

namespace Luch {

// Top left corner of a window of this size in the middle of the screen.
QPoint centeredPosition(const QRect &screen, const QSize &window);

} // namespace Luch
