#pragma once

#include <QRegion>
#include <QVariantList>

namespace Luch {

// The pixels of the window that belong to the panel, with one more around it for
// its smooth edge.
QRegion panelRegion(const QVariantList &silhouette);

} // namespace Luch
