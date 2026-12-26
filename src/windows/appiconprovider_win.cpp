#include "appiconprovider_win.h"

namespace Luch {

AppIconProvider::AppIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

// No icons yet. The picker then shows the first letter of the browser's name.
QImage AppIconProvider::requestImage(const QString &, QSize *size, const QSize &)
{
    if (size)
        *size = QSize();
    return {};
}

} // namespace Luch
