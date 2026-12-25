#import <AppKit/AppKit.h>

#include "backdrop_mac.h"

#include "backdrop.h"
#include "platform.h"

#include <QGuiApplication>
#include <QPainter>
#include <QPlatformSurfaceEvent>
#include <QPointer>
#include <QWindow>
#include <QtMath>

namespace Luch {

QImage renderBackdropMask(const QVariantList &silhouette, QSize size, qreal scale)
{
    if (silhouette.size() < 3 || size.isEmpty())
        return {};

    QPolygonF outline;
    outline.reserve(silhouette.size());
    for (const QVariant &point : silhouette) {
        const QVariantMap coordinates = point.toMap();
        outline.append(QPointF(coordinates.value(QStringLiteral("x")).toReal(),
                               coordinates.value(QStringLiteral("y")).toReal()));
    }

    QImage mask(qCeil(size.width() * scale), qCeil(size.height() * scale),
                QImage::Format_ARGB32_Premultiplied);
    mask.setDevicePixelRatio(scale);
    mask.fill(Qt::transparent);
    QPainter painter(&mask);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawPolygon(outline, Qt::WindingFill);
    return mask;
}

namespace {

class MacBackdrop final : public Backdrop
{
public:
    MacBackdrop()
    {
        if (QGuiApplication::platformName() != QStringLiteral("cocoa"))
            return;

        const QPointer<MacBackdrop> backdrop(this);
        m_accessibilityObserver = [NSWorkspace.sharedWorkspace.notificationCenter
            addObserverForName:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
            object:nil queue:NSOperationQueue.mainQueue
            usingBlock:^(NSNotification *) {
                if (backdrop)
                    backdrop->updateAvailability();
            }];
        updateAvailability();
    }

    ~MacBackdrop() override
    {
        if (m_accessibilityObserver)
            [NSWorkspace.sharedWorkspace.notificationCenter
                removeObserver:m_accessibilityObserver];
        [m_effect removeFromSuperview];
        [m_effect release];
    }

    bool blurAvailable() const override { return m_available; }

    void setWindow(QWindow *window) override
    {
        if (m_window)
            m_window->removeEventFilter(this);
        m_window = window;
        if (m_window)
            m_window->installEventFilter(this);
        updateEffect();
    }

    // macOS shapes this effect with the actual outline, not scanline rectangles.
    void setBlurRects(const QVariantList &) override {}

    void setSilhouette(const QVariantList &points) override
    {
        m_silhouette = points;
        m_maskDirty = true;
        updateEffect();
    }

private:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::PlatformSurface:
            if (static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType()
                == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed) {
                [m_effect removeFromSuperview];
                break;
            }
            [[fallthrough]];
        case QEvent::Expose:
        case QEvent::Resize:
        case QEvent::DevicePixelRatioChange:
            // Qt can move its content view to a new NSWindow without
            // recreating the QWindow. Check the superview on expose as well.
            updateEffect();
            break;
        default:
            break;
        }
        return Backdrop::eventFilter(watched, event);
    }

    void updateAvailability()
    {
        const bool available =
            !NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceTransparency;
        if (m_available == available)
            return;
        m_available = available;
        updateEffect();
        Q_EMIT blurAvailableChanged();
    }

    void updateEffect()
    {
        @autoreleasepool {
            if (!m_window || !m_window->handle() || !m_available
                || m_silhouette.size() < 3 || m_window->size().isEmpty()) {
                [m_effect removeFromSuperview];
                return;
            }

            auto *content = reinterpret_cast<NSView *>(m_window->winId());
            NSView *container = content.superview;
            if (!container) {
                [m_effect removeFromSuperview];
                return;
            }

            if (!m_effect) {
                m_effect = [[NSVisualEffectView alloc] initWithFrame:content.frame];
                m_effect.material = NSVisualEffectMaterialHUDWindow;
                m_effect.blendingMode = NSVisualEffectBlendingModeBehindWindow;
                m_effect.state = NSVisualEffectStateActive;
                m_effect.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
            }
            m_effect.frame = content.frame;
            updateMask(m_window->size(), m_window->devicePixelRatio());
            if (m_effect.superview != container) {
                [m_effect removeFromSuperview];
                [container addSubview:m_effect positioned:NSWindowBelow relativeTo:content];
            }
        }
    }

    void updateMask(QSize size, qreal scale)
    {
        if (!m_maskDirty && m_maskSize == size && m_maskScale == scale)
            return;
        const QImage mask = renderBackdropMask(m_silhouette, size, scale);
        CGImageRef pixels = mask.toCGImage();
        NSImage *image = [[NSImage alloc] initWithCGImage:pixels
                                  size:NSMakeSize(size.width(), size.height())];
        CGImageRelease(pixels);
        m_effect.maskImage = image;
        [image release];
        m_maskSize = size;
        m_maskScale = scale;
        m_maskDirty = false;
    }

    QPointer<QWindow> m_window;
    QVariantList m_silhouette;
    NSVisualEffectView *m_effect = nil;
    id m_accessibilityObserver = nil;
    QSize m_maskSize;
    qreal m_maskScale = 1;
    bool m_maskDirty = true;
    bool m_available = false;
};

} // namespace

std::unique_ptr<Backdrop> Platform::createBackdrop()
{
    return std::make_unique<MacBackdrop>();
}

} // namespace Luch
