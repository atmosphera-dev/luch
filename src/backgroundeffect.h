#pragma once

#include <QObject>
#include <QPointer>
#include <QVariantList>

class QWindow;

// Compositor backdrop blur for the picker surface via the
// ext-background-effect-v1 Wayland protocol. Binds the manager global
// from the registry; when the compositor doesn't speak the protocol
// (or reports no blur capability) everything degrades silently to the
// plain-alpha render — no error, no configuration.
class BackgroundEffect : public QObject
{
    Q_OBJECT

public:
    explicit BackgroundEffect(QObject *parent = nullptr);
    ~BackgroundEffect() override;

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
    // compositor applies it with that frame's surface commit
    // (double-buffered server-side). An empty list clears the effect.
    Q_INVOKABLE void setBlurRects(const QVariantList &rects);

private:
    bool eventFilter(QObject *watched, QEvent *event) override;

    // GUI-side: request a frame so the staged region reaches a
    // synchronization point. Called only on desired-state/readiness
    // changes — never per frame.
    void scheduleSync();
    // Render-side, inside afterSynchronizing (DirectConnection, GUI
    // blocked): marshal the latest staged region if still pending.
    void submitPending();

    struct Private;
    Private *d = nullptr;
};
