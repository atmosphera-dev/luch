#include "xdgactivation.h"

#include <QGuiApplication>
#include <QtGui/qguiapplication_platform.h>
#include <QtGui/qpa/qplatformnativeinterface.h>
#include <qwayland-xdg-activation-v1.h>

#include <wayland-client.h>

#include <functional>
#include <utility>

class XdgActivationTokenRequester::TokenObject
    : public QtWayland::xdg_activation_token_v1
{
public:
    // The generated wrapper never destroys its proxy.
    ~TokenObject() override
    {
        if (isInitialized())
            destroy();
    }

    std::function<void(const QString &)> onDone;

protected:
    void xdg_activation_token_v1_done(const QString &token) override
    {
        // The owner deletes this wrapper from inside the callback, so the
        // callback must live on the stack.
        const auto done = std::exchange(onDone, nullptr);
        if (done)
            done(token);
    }
};

struct XdgActivationTokenRequester::Private
{
    QtWayland::xdg_activation_v1 activation;
    wl_display *display = nullptr;
    wl_registry *registry = nullptr;
    uint32_t activationName = 0;
    TokenObject *pendingToken = nullptr;
    quint64 pendingSerial = 0;
};

namespace {

QNativeInterface::QWaylandApplication *waylandApplication()
{
    return qGuiApp
        ? qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()
        : nullptr;
}

wl_display *applicationDisplay()
{
    auto *app = waylandApplication();
    return app ? app->display() : nullptr;
}

} // namespace

void XdgActivationTokenRequester::registryHandleGlobal(
    void *data, wl_registry *registry, uint32_t name, const char *interface,
    uint32_t version)
{
    auto *d = static_cast<XdgActivationTokenRequester *>(data)->d;
    if (qstrcmp(interface, "xdg_activation_v1") == 0
        && !d->activation.isInitialized()) {
        d->activation.init(registry, name, qMin(version, 1u));
        d->activationName = name;
    }
}

void XdgActivationTokenRequester::registryHandleRemove(void *data,
                                                       wl_registry *registry,
                                                       uint32_t name)
{
    Q_UNUSED(registry);
    auto *self = static_cast<XdgActivationTokenRequester *>(data);
    auto *d = self->d;
    if (!d->activation.isInitialized() || name != d->activationName)
        return;

    const bool pending = d->pendingToken != nullptr;
    const quint64 serial = d->pendingSerial;
    self->releaseToken();
    d->activation.destroy();
    d->activationName = 0;
    // Last: a receiver may delete the requester.
    if (pending)
        Q_EMIT self->failed(serial);
}

XdgActivationTokenRequester::XdgActivationTokenRequester(QObject *parent)
    : XdgActivationTokenRequester(applicationDisplay(), parent)
{
}

XdgActivationTokenRequester::XdgActivationTokenRequester(wl_display *display,
                                                         QObject *parent)
    : FocusTokenRequester(parent)
    , d(new Private)
{
    d->display = display;
    if (!display)
        return;

    d->registry = wl_display_get_registry(display);
    if (d->registry) {
        static const wl_registry_listener listener = {
            &XdgActivationTokenRequester::registryHandleGlobal,
            &XdgActivationTokenRequester::registryHandleRemove,
        };
        wl_registry_add_listener(d->registry, &listener, this);
    }
}

XdgActivationTokenRequester::~XdgActivationTokenRequester()
{
    // Proxies go before the state their listeners point at: libwayland drops
    // events still queued for a destroyed proxy.
    releaseToken();
    if (d->activation.isInitialized())
        d->activation.destroy();
    if (d->registry)
        wl_registry_destroy(d->registry);
    delete d;
}

void XdgActivationTokenRequester::releaseToken()
{
    d->pendingSerial = 0;
    delete std::exchange(d->pendingToken, nullptr);
}

void XdgActivationTokenRequester::cancel()
{
    releaseToken();
}

wl_seat *XdgActivationTokenRequester::inputSeat() const
{
    auto *app = waylandApplication();
    if (!app)
        return nullptr;
    return app->lastInputSeat() ? app->lastInputSeat() : app->seat();
}

quint32 XdgActivationTokenRequester::inputSerial() const
{
    auto *app = waylandApplication();
    return app ? app->lastInputSerial() : 0;
}

wl_surface *XdgActivationTokenRequester::surfaceForWindow(QWindow *window) const
{
    auto *nativeInterface = QGuiApplication::platformNativeInterface();
    return nativeInterface && window
        ? static_cast<wl_surface *>(nativeInterface->nativeResourceForWindow(
              QByteArrayLiteral("surface"), window))
        : nullptr;
}

void XdgActivationTokenRequester::requestToken(quint64 serial, QWindow *window,
                                               const QString &appId)
{
    releaseToken();

    wl_seat *seat = nullptr;
    wl_surface *surface = nullptr;
    if (d->activation.isInitialized()) {
        seat = inputSeat();
        surface = surfaceForWindow(window);
    }
    if (!seat || !surface) {
        Q_EMIT failed(serial);
        return;
    }

    auto *token = new TokenObject;
    token->init(d->activation.get_activation_token());
    token->set_serial(inputSerial(), seat);
    token->set_surface(surface);
    if (!appId.isEmpty())
        token->set_app_id(appId);
    token->onDone = [this, serial](const QString &tokenString) {
        releaseToken();
        // Last: a receiver may delete the requester or request again.
        Q_EMIT tokenReady(serial, tokenString);
    };
    d->pendingToken = token;
    d->pendingSerial = serial;
    token->commit();

    wl_display_flush(d->display);
}
