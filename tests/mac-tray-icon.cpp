#include "platform.h"

#include <QDebug>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>

namespace {

// One color with transparency, so macOS can recolor it. A tile would cover the
// corners.
bool isTemplateImage(const QImage &image)
{
    bool drawn = false;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            if (color.alpha() > 0 && color.rgb() != QColor(Qt::black).rgb())
                return false;
            drawn |= color.alpha() == 255;
        }
    }
    const int right = image.width() - 1;
    const int bottom = image.height() - 1;
    for (const QPoint &corner : {QPoint(0, 0), QPoint(right, 0), QPoint(0, bottom), QPoint(right, bottom)}) {
        if (image.pixelColor(corner).alpha() != 0)
            return false;
    }
    return drawn;
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    const QIcon icon = Luch::Platform::trayIcon();
    if (!icon.isMask()) {
        qCritical("The menu bar icon does not adapt to the menu bar");
        return 1;
    }
    const QList<QSize> sizes{{18, 18}, {36, 36}};
    if (icon.availableSizes() != sizes) {
        qCritical() << "Wrong menu bar icon sizes" << icon.availableSizes();
        return 1;
    }
    for (const QSize &size : sizes) {
        if (!isTemplateImage(icon.pixmap(size, 1).toImage())) {
            qCritical() << "The menu bar icon is not one color on transparent at" << size;
            return 1;
        }
    }
    return 0;
}
