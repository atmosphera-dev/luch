#pragma once

#include <QObject>
#include <QString>

class QWindow;
struct wl_display;
struct wl_registry;
struct wl_seat;
struct wl_surface;

// Requests one xdg-activation token at a time. The requester owns its
// registry, manager and token proxies; display, seat and surface are borrowed
// from Qt and are never released here.
class XdgActivationTokenRequester : public QObject
{
    Q_OBJECT

public:
    explicit XdgActivationTokenRequester(QObject *parent = nullptr);
    ~XdgActivationTokenRequester() override;

    // Exactly one of tokenReady/failed answers each serial, possibly before
    // this returns, unless cancel() or a newer request retires it first.
    virtual void requestToken(quint64 serial, QWindow *window,
                              const QString &appId = QString());
    // Retires the pending request without a signal.
    virtual void cancel();

Q_SIGNALS:
    void tokenReady(quint64 serial, const QString &token);
    void failed(quint64 serial);

protected:
    // Test seam: any display that outlives this object.
    XdgActivationTokenRequester(wl_display *display, QObject *parent);
    virtual wl_seat *inputSeat() const;
    virtual quint32 inputSerial() const;
    virtual wl_surface *surfaceForWindow(QWindow *window) const;

private:
    class TokenObject;
    struct Private;
    static void registryHandleGlobal(void *data, wl_registry *registry,
                                     uint32_t name, const char *interface,
                                     uint32_t version);
    static void registryHandleRemove(void *data, wl_registry *registry,
                                     uint32_t name);
    void releaseToken();

    Private *d = nullptr;
};
