#include "backgroundeffect.h"

#include <QEvent>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QPlatformSurfaceEvent>
#include <QThread>
#include <QtGui/qguiapplication_platform.h>
#include <QtGui/qpa/qplatformwindow_p.h>
#include <QQuickWindow>
#include <QVariantMap>
#include <qwayland-ext-background-effect-v1.h>

#include <wayland-client.h>
#include <wayland-client-protocol.h>

#include <functional>
#include <utility>

// Opt-in blur-submission diagnostics: stage/submit revisions paired
// with sync/frame sequence numbers. Observation-only — no extra frames
// are scheduled and no submission timing changes when enabled.
// QT_LOGGING_RULES='luch.blur.debug=true'
Q_LOGGING_CATEGORY(lcBlur, "luch.blur", QtWarningMsg)

namespace {

using WaylandWindow = QNativeInterface::Private::QWaylandWindow;

class EffectManager
    : public QtWayland::ext_background_effect_manager_v1
{
public:
    bool blurCapable = false;
    std::function<void()> onCapabilities;

protected:
    void ext_background_effect_manager_v1_capabilities(
        uint32_t flags) override
    {
        blurCapable = (flags & capability_blur) != 0;
        if (onCapabilities)
            onCapabilities();
    }
};

} // namespace

struct BackgroundEffect::Private
{
    EffectManager manager;
    QtWayland::ext_background_effect_surface_v1 effect;
    wl_display *display = nullptr;
    wl_registry *registry = nullptr;
    wl_compositor *compositor = nullptr;
    uint32_t managerName = 0;
    bool lastBlurAvailable = false;
    QPointer<QWindow> window;
    QPointer<WaylandWindow> nativeWindow;
    wl_surface *surface = nullptr;
    // Desired state survives native surface replacement. Everything below
    // submittedRev (including the callback) belongs to the current surface.
    QList<QRect> pendingRects;
    bool hasStagedRects = false;
    quint64 desiredRev = 0;
    quint64 submittedRev = 0;
    wl_callback *frameCallback = nullptr;
    bool confirmationDue = false;
    // blur-sync diagnostics: frame counters for the two frame hooks.
    quint64 frameSwappedSeq = 0;
    quint64 syncSeq = 0;
};

BackgroundEffect::BackgroundEffect(QObject *parent)
    : Backdrop(parent)
    , d(new Private)
{
    auto *waylandApp =
        qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!waylandApp || !waylandApp->display())
        return; // not on Wayland — graphite fallback

    // Capability readiness schedules a GUI-side update; the staged
    // region stays pending until the sync callback can submit it.
    d->manager.onCapabilities = [this] {
        updateBlurAvailable();
        if (d->manager.blurCapable)
            scheduleSync();
    };

    d->display = waylandApp->display();
    d->registry = wl_display_get_registry(d->display);
    if (!d->registry)
        return;
    static const wl_registry_listener listener = {
        [](void *data, wl_registry *registry, uint32_t name,
           const char *interface, uint32_t version) {
            auto *self = static_cast<BackgroundEffect *>(data);
            auto *d = self->d;
            if (qstrcmp(interface, "ext_background_effect_manager_v1") == 0
                && !d->manager.isInitialized()) {
                d->manager.init(registry, name, qMin(version, 1u));
                d->managerName = name;
            } else if (qstrcmp(interface, "wl_compositor") == 0
                       && !d->compositor) {
                d->compositor = static_cast<wl_compositor *>(
                    wl_registry_bind(registry, name, &wl_compositor_interface,
                                     qMin(version, 1u)));
                self->updateBlurAvailable();
                if (self->blurAvailable())
                    self->scheduleSync();
            }
        },
        [](void *data, wl_registry *, uint32_t name) {
            auto *self = static_cast<BackgroundEffect *>(data);
            auto *d = self->d;
            if (!d->manager.isInitialized() || name != d->managerName)
                return;
            self->resetEffect();
            d->manager.destroy();
            d->managerName = 0;
            d->manager.blurCapable = false;
            self->updateBlurAvailable();
        },
    };
    wl_registry_add_listener(d->registry, &listener, this);
}

BackgroundEffect::~BackgroundEffect()
{
    // Drop the window hooks before Private dies — a render-thread sync
    // callback must never reference freed state. (QObject's own
    // disconnect would run only after d is gone.) The direct callback
    // cannot be in flight while this GUI-thread destructor runs: it
    // only executes while the GUI is blocked at the sync boundary.
    setWindow(nullptr);
    if (d->manager.isInitialized())
        d->manager.destroy();
    if (d->compositor)
        wl_compositor_destroy(d->compositor);
    if (d->registry)
        wl_registry_destroy(d->registry);
    delete d;
}

bool BackgroundEffect::blurAvailable() const
{
    return d->lastBlurAvailable;
}

bool BackgroundEffect::computeBlurAvailable(bool managerReady, bool blurCapable,
                                           bool hasCompositor)
{
    return managerReady && blurCapable && hasCompositor;
}

void BackgroundEffect::updateBlurAvailable()
{
    const bool now = computeBlurAvailable(d->manager.isInitialized(),
                                          d->manager.blurCapable,
                                          d->compositor != nullptr);
    if (now == d->lastBlurAvailable)
        return;
    d->lastBlurAvailable = now;
    emit blurAvailableChanged();
}

void BackgroundEffect::setWindow(QWindow *window)
{
    if (d->window == window)
        return;
    if (d->window) {
        d->window->removeEventFilter(this);
        d->window->disconnect(this); // drop every hook on reassignment
    }
    detachNativeWindow();
    d->window = window;
    if (!window)
        return;
    window->installEventFilter(this); // surface readiness events
    if (auto *quick = qobject_cast<QQuickWindow *>(window)) {
        // One direct submission hook at the synchronization boundary:
        // the GUI thread is blocked there, so the staged state is
        // stable, and the marshalled region precedes the frame's
        // buffer attach/commit. Never a queued connection — it would
        // run after the frame's commit.
        connect(quick, &QQuickWindow::afterSynchronizing, this, [this] {
            // Diagnostics first: the counter must name the very sync a
            // submission rides on.
            d->syncSeq++;
            qCDebug(lcBlur) << "afterSynchronizing" << d->syncSeq
                            << "pendingRev" << d->desiredRev
                            << "submittedRev" << d->submittedRev
                            << "thread" << QThread::currentThread();
            submitPending();
        }, Qt::DirectConnection);
        // blur-sync diagnostics: observation-only frame hook.
        connect(quick, &QQuickWindow::frameSwapped, this, [this] {
            d->frameSwappedSeq++;
            qCDebug(lcBlur) << "frameSwapped" << d->frameSwappedSeq
                            << "pendingRev" << d->desiredRev
                            << "submittedRev" << d->submittedRev
                            << "thread" << QThread::currentThread();
        });
    }
    attachNativeWindow();
}

QList<QRect> BackgroundEffect::normalizeBlurRects(const QVariantList &rects)
{
    QList<QRect> normalized;
    normalized.reserve(rects.size());
    for (const QVariant &item : rects) {
        const QVariantMap rect = item.toMap();
        const int width = rect.value(QStringLiteral("width")).toInt();
        const int height = rect.value(QStringLiteral("height")).toInt();
        if (width > 0 && height > 0) {
            normalized.append(QRect(rect.value(QStringLiteral("x")).toInt(),
                                    rect.value(QStringLiteral("y")).toInt(),
                                    width, height));
        }
    }
    return normalized;
}

void BackgroundEffect::setBlurRects(const QVariantList &rects)
{
    QList<QRect> normalized = normalizeBlurRects(rects);
    if (d->hasStagedRects && normalized == d->pendingRects)
        return;
    d->pendingRects = std::move(normalized);
    d->hasStagedRects = true;
    d->desiredRev++;
    qCDebug(lcBlur) << "stage rev" << d->desiredRev << "rects"
                    << d->pendingRects.size() << "thread" << QThread::currentThread();
    scheduleSync();
}

quint64 BackgroundEffect::stagedRevision() const
{
    return d->desiredRev;
}

bool BackgroundEffect::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == d->window && event->type() == QEvent::PlatformSurface) {
        auto *surfaceEvent = static_cast<QPlatformSurfaceEvent *>(event);
        if (surfaceEvent->surfaceEventType()
            == QPlatformSurfaceEvent::SurfaceCreated) {
            attachNativeWindow();
        } else {
            detachNativeWindow();
        }
    }
    return QObject::eventFilter(watched, event);
}

void BackgroundEffect::attachNativeWindow()
{
    if (!d->display || !d->window)
        return;
    auto *native = d->window->nativeInterface<WaylandWindow>();
    if (!native || native == d->nativeWindow)
        return;

    // QPlatformSurfaceEvent tracks the QPlatformWindow. Qt Wayland also
    // recreates wl_surface inside that same window (e.g. on a role change).
    // Follow its native signals as Quickshell's BackgroundEffect does.
    detachNativeWindow();
    d->nativeWindow = native;
    connect(native, &WaylandWindow::surfaceCreated, this,
            &BackgroundEffect::nativeSurfaceCreated);
    connect(native, &WaylandWindow::surfaceDestroyed, this,
            &BackgroundEffect::dropSurface);
    nativeSurfaceCreated(); // Qt creates the initial wl_surface before our hook
}

void BackgroundEffect::detachNativeWindow()
{
    if (d->nativeWindow)
        d->nativeWindow->disconnect(this);
    d->nativeWindow = nullptr;
    dropSurface();
}

void BackgroundEffect::nativeSurfaceCreated()
{
    d->surface = d->nativeWindow->surface();
    if (d->surface && d->desiredRev) {
        qCDebug(lcBlur) << "replay rev" << d->desiredRev << "surface"
                        << static_cast<const void *>(d->surface);
        scheduleSync();
    }
}

void BackgroundEffect::dropSurface()
{
    resetEffect();
    d->surface = nullptr;
}

void BackgroundEffect::resetEffect()
{
    cancelFrameCallback();
    // This destroys only the effect proxy, not the (potentially dead)
    // wl_surface it was attached to.
    if (d->effect.isInitialized())
        d->effect.destroy();
    d->submittedRev = 0;
    d->confirmationDue = false;
}

void BackgroundEffect::cancelFrameCallback()
{
    if (d->frameCallback)
        wl_callback_destroy(d->frameCallback);
    d->frameCallback = nullptr;
}

void BackgroundEffect::scheduleSync()
{
    // Ask Qt Quick for a frame; the staged region rides that frame's
    // synchronization and Qt/EGL owns the resulting surface commit.
    // Only on desired-state/readiness changes and the one-shot frame callback.
    if (auto *quick = qobject_cast<QQuickWindow *>(d->window))
        quick->update();
}

void BackgroundEffect::submitPending()
{
    const bool initial = d->desiredRev != d->submittedRev;
    if ((!initial && !d->confirmationDue) || !d->surface || !blurAvailable())
        return; // protocol/capability not ready — stays pending;
                // readiness events schedule their own update

    if (!d->effect.isInitialized())
        d->effect.init(d->manager.get_background_effect(d->surface));

    wl_region *region = wl_compositor_create_region(d->compositor);
    if (!region)
        return;
    for (const QRect &rect : std::as_const(d->pendingRects))
        wl_region_add(region, rect.x(), rect.y(), rect.width(), rect.height());
    // Copy semantics — the region can die immediately. Double-buffered
    // state: applied on the surface's next commit, which is the frame
    // whose synchronization we are inside. Do NOT commit the surface
    // ourselves — an out-of-band commit wedges Qt Wayland's frame
    // machinery (animations freeze); Qt/EGL commits at endFrame.
    d->effect.set_blur_region(region);
    wl_region_destroy(region);

    d->submittedRev = d->desiredRev;
    d->confirmationDue = false;
    if (initial) {
        // A newer revision supersedes the previous callback. A wl_surface.frame
        // request takes effect on the next commit of this surface; done is
        // later than application of that commit, unlike Qt's frameSwapped.
        cancelFrameCallback();
        static const wl_callback_listener listener = {
            [](void *data, wl_callback *, uint32_t) {
                auto *self = static_cast<BackgroundEffect *>(data);
                self->cancelFrameCallback();
                auto *state = self->d;
                if (state->submittedRev != state->desiredRev)
                    return;
                qCDebug(lcBlur) << "frame done rev" << state->submittedRev
                                << "surface" << static_cast<const void *>(state->surface);
                state->confirmationDue = true;
                self->scheduleSync();
            },
        };
        // Inherit the wl_surface's GUI event queue, not Qt's separate frame
        // queue. Dispatch is therefore excluded by the afterSynchronizing lock.
        d->frameCallback = wl_surface_frame(d->surface);
        if (d->frameCallback)
            wl_callback_add_listener(d->frameCallback, &listener, this);
    }
    wl_display_flush(d->display);

    qCDebug(lcBlur) << (initial ? "submit rev" : "confirm rev")
                    << d->submittedRev << "surface"
                    << static_cast<const void *>(d->surface) << "rects"
                    << d->pendingRects.size()
                    << "frameSwappedSeq" << d->frameSwappedSeq
                    << "syncSeq" << d->syncSeq
                    << "thread" << QThread::currentThread();
}
