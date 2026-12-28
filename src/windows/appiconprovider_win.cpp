#include "appiconprovider_win.h"

#include "appicon_win.h"

#include <QFileInfo>
#include <QUrl>

namespace Luch {

AppIconProvider::AppIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage AppIconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QString name = QUrl::fromPercentEncoding(id.toUtf8());
    // A path can itself end in a comma and a number.
    const IconLocation location =
        QFileInfo(name).isFile() ? IconLocation{name} : iconLocation(name);
    constexpr int largest = 256;
    const int wanted = requestedSize.isEmpty()
        ? largest : qMax(requestedSize.width(), requestedSize.height());
    const QImage image = loadIcon(location, wanted);
    if (size)
        *size = image.size();
    return image;
}

} // namespace Luch
