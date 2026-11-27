#include "backgroundeffect.h"

#include <QEvent>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QPlatformSurfaceEvent>
#include <QThread>
#include <QtGui/qguiapplication_platform.h>
#include <QtGui/qpa/qplatformnativeinterface.h>
#include <QQuickWindow>
#include <QVariantMap>
#include <qwayland-ext-background-effect-v1.h>

#include <wayland-client.h>
#include <wayland-client-protocol.h>

#include <functional>

// Opt-in blur-submission diagnostics: stage/submit revisions paired
// with sync/frame sequence numbers. Observation-only — no extra frames
// are scheduled and no submission timing changes when enabled.
// QT_LOGGING_RULES='luch.blur.debug=true'
Q_LOGGING_CATEGORY(lcBlur, "luch.blur")

namespace {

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
        blurCapable = flags & capability_blur;
        if (blurCapable && onCapabilities)
            onCapabilities();
    }
};

} // namespace

struct BackgroundEffect::Private
{
    EffectManager manager;
    QtWayland::ext_background_effect_surface_v1 effect;
    wl_compositor *compositor = nullptr;
    bool effectCreated = false;
    // The surface the effect was created on — a different surface at
    // submission time means native surface replacement, which this
    // experiment does not handle (logged, never submitted to stale).
    wl_surface *effectSurface = nullptr;
    QPointer<QWindow> window;
    // Latest staged desired region. "Pending" == desiredRev !=
    // submittedRev; missing prerequisites never clear it — a staged
    // revision survives until it is marshalled ("sent" ≠ displayed).
    QVariantList pendingRects;
    quint64 desiredRev = 0;
    quint64 submittedRev = 0;
    // Registry-listener readiness hook (GUI thread), set by the ctor.
    std::function<void()> onPrerequisite;
    // blur-sync diagnostics: frame counters for the two frame hooks.
    quint64 frameSwappedSeq = 0;
    quint64 syncSeq = 0;
};

BackgroundEffect::BackgroundEffect(QObject *parent)
    : QObject(parent)
    , d(new Private)
{
    auto *waylandApp =
        qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!waylandApp || !waylandApp->display())
        return; // not on Wayland — plain-alpha fallback

    // Capability readiness schedules a GUI-side update; the staged
    // region stays pending until the sync callback can submit it.
    d->manager.onCapabilities = [this] { scheduleSync(); };
    d->onPrerequisite = [this] { scheduleSync(); };

    wl_registry *registry = wl_display_get_registry(waylandApp->display());
    if (!registry)
        return;
    static const wl_registry_listener listener = {
        [](void *data, wl_registry *registry, uint32_t name,
           const char *interface, uint32_t version) {
            auto *d = static_cast<Private *>(data);
            if (qstrcmp(interface, "ext_background_effect_manager_v1") == 0
                && !d->manager.isInitialized()) {
                d->manager.init(registry, name, qMin(version, 1u));
                if (d->onPrerequisite)
                    d->onPrerequisite();
            } else if (qstrcmp(interface, "wl_compositor") == 0
                       && !d->compositor) {
                d->compositor = static_cast<wl_compositor *>(
                    wl_registry_bind(registry, name, &wl_compositor_interface,
                                     qMin(version, 1u)));
                if (d->onPrerequisite)
                    d->onPrerequisite();
            }
        },
        [](void *, wl_registry *, uint32_t) {},
    };
    wl_registry_add_listener(registry, &listener, d);
}

BackgroundEffect::~BackgroundEffect()
{
    // Drop the window hooks before Private dies — a render-thread sync
    // callback must never reference freed state. (QObject's own
    // disconnect would run only after d is gone.) The direct callback
    // cannot be in flight while this GUI-thread destructor runs: it
    // only executes while the GUI is blocked at the sync boundary.
    if (d->window) {
        d->window->removeEventFilter(this);
        d->window->disconnect(this);
    }
    if (d->effectCreated)
        d->effect.destroy();
    if (d->manager.isInitialized())
        d->manager.destroy();
    delete d;
}

void BackgroundEffect::setWindow(QWindow *window)
{
    if (d->window == window)
        return;
    if (d->window) {
        d->window->removeEventFilter(this);
        d->window->disconnect(this); // drop every hook on reassignment
    }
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
    // A region staged before setWindow (or before reassignment) still
    // needs its frame.
    if (d->desiredRev != d->submittedRev)
        scheduleSync();
}

void BackgroundEffect::setBlurRects(const QVariantList &rects)
{
    d->pendingRects = rects;
    d->desiredRev++;
    qCDebug(lcBlur) << "stage rev" << d->desiredRev << "rects"
                    << rects.size() << "thread" << QThread::currentThread();
    scheduleSync();
}

bool BackgroundEffect::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == d->window && event->type() == QEvent::PlatformSurface) {
        auto *surfaceEvent = static_cast<QPlatformSurfaceEvent *>(event);
        if (surfaceEvent->surfaceEventType()
            == QPlatformSurfaceEvent::SurfaceCreated) {
            qCDebug(lcBlur) << "platform surface created";
            scheduleSync(); // surface ready — staged region can go
        } else {
            qCWarning(lcBlur)
                << "platform surface destroyed; a created effect may now"
                   " be stale (surface-lifetime handling is out of scope"
                   " for the sync experiment)";
        }
    }
    return QObject::eventFilter(watched, event);
}

void BackgroundEffect::scheduleSync()
{
    // Ask Qt Quick for a frame; the staged region rides that frame's
    // synchronization and Qt/EGL owns the resulting surface commit.
    // Never called per-frame — only on desired-state/readiness changes.
    if (auto *quick = qobject_cast<QQuickWindow *>(d->window))
        quick->update();
}

void BackgroundEffect::submitPending()
{
    if (d->desiredRev == d->submittedRev || !d->window)
        return;

    auto *waylandApp =
        qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!waylandApp || !waylandApp->display())
        return; // stays pending — plain-alpha fallback

    if (!d->manager.isInitialized() || !d->manager.blurCapable
        || !d->compositor)
        return; // protocol/capability not ready — stays pending;
                // readiness events schedule their own update

    auto *nativeInterface = QGuiApplication::platformNativeInterface();
    auto *surface = nativeInterface
        ? static_cast<wl_surface *>(nativeInterface->nativeResourceForWindow(
              QByteArrayLiteral("surface"), d->window))
        : nullptr;
    if (!surface)
        return; // not created yet — stays pending; SurfaceCreated
                // schedules the next sync

    if (d->effectCreated && surface != d->effectSurface) {
        qCWarning(lcBlur) << "native surface replaced"
                          << static_cast<const void *>(d->effectSurface)
                          << "->" << static_cast<const void *>(surface)
                          << "- not submitting to a stale effect";
        return; // stays pending; replacement is a separate design step
    }

    if (!d->effectCreated) {
        d->effect.init(d->manager.get_background_effect(surface));
        d->effectCreated = true;
        d->effectSurface = surface;
    }

    wl_region *region = wl_compositor_create_region(d->compositor);
    if (!region)
        return;
    for (const QVariant &item : d->pendingRects) {
        const QVariantMap rect = item.toMap();
        wl_region_add(region, rect.value(QStringLiteral("x")).toInt(),
                      rect.value(QStringLiteral("y")).toInt(),
                      rect.value(QStringLiteral("width")).toInt(),
                      rect.value(QStringLiteral("height")).toInt());
    }
    // Copy semantics — the region can die immediately. Double-buffered
    // state: applied on the surface's next commit, which is the frame
    // whose synchronization we are inside. Do NOT commit the surface
    // ourselves — an out-of-band commit wedges Qt Wayland's frame
    // machinery (animations freeze); Qt/EGL commits at endFrame.
    d->effect.set_blur_region(region);
    wl_region_destroy(region);
    wl_display_flush(waylandApp->display());

    d->submittedRev = d->desiredRev;
    qCDebug(lcBlur) << "submit rev" << d->submittedRev << "surface"
                    << static_cast<const void *>(surface) << "rects"
                    << d->pendingRects.size()
                    << "frameSwappedSeq" << d->frameSwappedSeq
                    << "syncSeq" << d->syncSeq
                    << "thread" << QThread::currentThread();
}
