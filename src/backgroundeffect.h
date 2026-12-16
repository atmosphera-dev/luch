#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QVariantList>

class QWindow;

// Compositor backdrop blur for the picker surface via the
// ext-background-effect-v1 Wayland protocol. Binds the manager global
// from the registry; when the compositor doesn't speak the protocol
// (or reports no blur capability) everything degrades silently to the
// graphite fallback — no error, no configuration.
class BackgroundEffect : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool blurAvailable READ blurAvailable NOTIFY blurAvailableChanged)

public:
    explicit BackgroundEffect(QObject *parent = nullptr);
    ~BackgroundEffect() override;

    bool blurAvailable() const;
    static bool computeBlurAvailable(bool managerReady, bool blurCapable,
                                     bool hasCompositor);

    // The picker window whose wl_surface carries the effect. Staged
    // regions are submitted at the window's scene-graph
    // synchronization once the manager, blur capability, compositor
    // global, and native surface are all ready — whenever those
    // prerequisites complete.
    void setWindow(QWindow *window);

    // Stages the desired blur region: [{x, y, width, height}] in
    // surface-local coordinates — the translucent areas of the picker
    // (main panel + any open drawers). Asynchronous: the latest staged
    // region is marshalled inside the next synchronization and the
    // next Qt-owned surface commit applies it (double-buffered server-side).
    // That surface's frame callback schedules one confirmation send, and
    // native surface replacement replays the current region. Staging the same
    // normalized region again is a no-op. An empty list clears the effect.
    Q_INVOKABLE void setBlurRects(const QVariantList &rects);
    static QList<QRect> normalizeBlurRects(const QVariantList &rects);
    quint64 stagedRevision() const;

signals:
    void blurAvailableChanged();

private:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void attachNativeWindow();
    void detachNativeWindow();
    void nativeSurfaceCreated();
    void dropSurface();
    void resetEffect();
    void cancelFrameCallback();
    void updateBlurAvailable();

    // GUI-side: request a frame so the staged region reaches a
    // synchronization point. Called only on desired-state/readiness
    // changes or to carry a confirmation, never per frame.
    void scheduleSync();
    // Render-side, inside afterSynchronizing (DirectConnection, GUI
    // blocked): marshal the latest staged region if still pending.
    void submitPending();

    struct Private;
    Private *d = nullptr;
};
