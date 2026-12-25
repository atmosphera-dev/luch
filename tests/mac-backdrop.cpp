#include "backdrop_mac.h"

#include <QDebug>

namespace {

QVariant point(int x, int y)
{
    return QVariantMap{{QStringLiteral("x"), x}, {QStringLiteral("y"), y}};
}

bool checkMask(int scale)
{
    // Offset face with a narrower drawer above it, leaving concave shoulders.
    const QVariantList silhouette{
        point(5, 12), point(13, 12), point(13, 3), point(26, 3),
        point(26, 12), point(34, 12), point(34, 25), point(5, 25),
    };
    const QSize size(40, 32);
    const QImage mask = Luch::renderBackdropMask(silhouette, size, scale);
    if (mask.size() != size * scale || mask.devicePixelRatio() != scale)
        return false;
    const auto alphaAt = [&mask, scale](int x, int y) {
        return qAlpha(mask.pixel(x * scale, y * scale));
    };
    return alphaAt(22, 6) == 255 && alphaAt(8, 18) == 255
        && alphaAt(2, 2) == 0 && alphaAt(20, 29) == 0
        && alphaAt(11, 10) == 0 && alphaAt(28, 10) == 0;
}

} // namespace

int main()
{
    for (int scale : {1, 2}) {
        if (!checkMask(scale)) {
            qCritical() << "Backdrop mask has incorrect geometry at scale" << scale;
            return 1;
        }
    }
    return 0;
}
