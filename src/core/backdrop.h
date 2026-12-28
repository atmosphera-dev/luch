#pragma once

#include <QObject>
#include <QVariantList>

class QWindow;

namespace Luch {

class Backdrop : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool blurAvailable READ blurAvailable NOTIFY blurAvailableChanged)

    Q_PROPERTY(bool trimsWindow READ trimsWindow CONSTANT)

public:
    using QObject::QObject;

    virtual bool blurAvailable() const = 0;
    // Whether the window ends at the silhouette, for the eye and for clicks. It can
    // then be larger than the panel.
    virtual bool trimsWindow() const { return false; }
    virtual void setWindow(QWindow *window) = 0;
    Q_INVOKABLE virtual void setBlurRects(const QVariantList &rects) = 0;
    Q_INVOKABLE virtual void setSilhouette(const QVariantList &) {}

Q_SIGNALS:
    void blurAvailableChanged();
};

} // namespace Luch
