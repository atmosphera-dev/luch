#pragma once

#include <QQuickImageProvider>

namespace Luch {

// The icon of a program, by its absolute path.
class AppIconProvider final : public QQuickImageProvider
{
public:
    AppIconProvider();
    QImage requestImage(const QString &id, QSize *size,
                        const QSize &requestedSize) override;
};

} // namespace Luch
