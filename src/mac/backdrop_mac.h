#pragma once

#include <QImage>
#include <QVariantList>

namespace Luch {

QImage renderBackdropMask(const QVariantList &silhouette, QSize size, qreal scale);

} // namespace Luch
