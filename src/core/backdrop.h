#pragma once

#include <QObject>
#include <QVariantList>

class QWindow;

namespace Luch {

class Backdrop : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool blurAvailable READ blurAvailable NOTIFY blurAvailableChanged)

public:
    using QObject::QObject;

    virtual bool blurAvailable() const = 0;
    virtual void setWindow(QWindow *window) = 0;
    Q_INVOKABLE virtual void setBlurRects(const QVariantList &rects) = 0;
    Q_INVOKABLE virtual void setSilhouette(const QVariantList &) {}

Q_SIGNALS:
    void blurAvailableChanged();
};

} // namespace Luch
