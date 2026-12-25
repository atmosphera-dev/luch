#pragma once

#include <QQuickImageProvider>

namespace Luch {

class BundleIconProvider final : public QQuickImageProvider
{
public:
    BundleIconProvider();
    QImage requestImage(const QString &id, QSize *size,
                        const QSize &requestedSize) override;
};

} // namespace Luch
