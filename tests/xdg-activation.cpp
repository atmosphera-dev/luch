#include "xdgactivation.h"

#include <QSignalSpy>
#include <QtTest>

#include <wayland-client.h>
#include <wayland-server.h>
#include "xdg-activation-v1-server-protocol.h"

#include <sys/socket.h>
#include <unistd.h>

#include <memory>

// A private compositor end over a socket pair. Every step is driven by an
// explicit round trip, never by waiting for time to pass.
class Peer
{
public:
    wl_display *server = nullptr;
    wl_display *client = nullptr;
    wl_registry *registry = nullptr;
    wl_compositor *compositor = nullptr;
    wl_seat *seat = nullptr;
    wl_surface *surface = nullptr;
    wl_global *activationGlobal = nullptr;
    QList<wl_resource *> tokens; // alive on the server, oldest first
    int activationsDestroyed = 0;
    int tokensDestroyed = 0;
    int tokenCommits = 0;
    int surfaceCommits = 0;
    uint32_t receivedSerial = 0;
    uint32_t receivedSeat = 0;
    uint32_t receivedSurface = 0;

    ~Peer()
    {
        if (client) {
            if (surface)
                wl_surface_destroy(surface);
            if (seat)
                wl_seat_destroy(seat);
            if (compositor)
                wl_compositor_destroy(compositor);
            if (registry)
                wl_registry_destroy(registry);
            wl_display_disconnect(client);
        }
        if (server) {
            wl_display_destroy_clients(server);
            wl_display_destroy(server);
        }
    }

    bool start()
    {
        server = wl_display_create();
        if (!server)
            return false;
        int sockets[2];
        if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) != 0)
            return false;
        if (!wl_client_create(server, sockets[0])) {
            close(sockets[0]);
            close(sockets[1]);
            return false;
        }
        client = wl_display_connect_to_fd(sockets[1]);
        if (!client)
            return false;
        wl_global_create(server, &wl_compositor_interface, 1, this, bindCompositor);
        wl_global_create(server, &wl_seat_interface, 1, this, bindSeat);
        announceActivation();

        registry = wl_display_get_registry(client);
        static const wl_registry_listener listener = {
            [](void *data, wl_registry *registry, uint32_t name,
               const char *interface, uint32_t) {
                auto *peer = static_cast<Peer *>(data);
                if (qstrcmp(interface, "wl_compositor") == 0)
                    peer->compositor = static_cast<wl_compositor *>(
                        wl_registry_bind(registry, name, &wl_compositor_interface, 1));
                else if (qstrcmp(interface, "wl_seat") == 0)
                    peer->seat = static_cast<wl_seat *>(
                        wl_registry_bind(registry, name, &wl_seat_interface, 1));
            },
            [](void *, wl_registry *, uint32_t) {},
        };
        wl_registry_add_listener(registry, &listener, this);
        if (!roundTrip() || !compositor || !seat)
            return false;
        surface = wl_compositor_create_surface(compositor);
        return settle();
    }

    // Everything sent so far is handled by both ends when this returns.
    bool roundTrip()
    {
        bool done = false;
        auto *callback = wl_display_sync(client);
        static const wl_callback_listener listener = {
            [](void *data, wl_callback *callback, uint32_t) {
                *static_cast<bool *>(data) = true;
                wl_callback_destroy(callback);
            },
        };
        wl_callback_add_listener(callback, &listener, &done);
        if (wl_display_flush(client) < 0)
            return false;
        while (!done) {
            if (!dispatchServer())
                return false;
            if (wl_display_dispatch(client) < 0)
                return false;
        }
        return wl_display_get_error(client) == 0;
    }

    // Discovery, then the bind it causes, then requests on the bound object.
    bool settle() { return roundTrip() && roundTrip() && roundTrip(); }

    bool dispatchServer()
    {
        if (wl_event_loop_dispatch(wl_display_get_event_loop(server), 0) < 0)
            return false;
        wl_display_flush_clients(server);
        return true;
    }

    // Moves server events into the client's queue without running listeners.
    bool queueEvents()
    {
        if (wl_display_prepare_read(client) != 0)
            return false;
        wl_display_flush_clients(server);
        return wl_display_read_events(client) == 0;
    }

    void announceActivation()
    {
        activationGlobal = wl_global_create(server, &xdg_activation_v1_interface,
                                            1, this, bindActivation);
    }

    void removeActivation()
    {
        wl_global_destroy(activationGlobal);
        activationGlobal = nullptr;
    }

private:
    static Peer *peerOf(wl_resource *resource)
    {
        return static_cast<Peer *>(wl_resource_get_user_data(resource));
    }

    static void bindCompositor(wl_client *client, void *data, uint32_t, uint32_t id)
    {
        static const struct wl_compositor_interface implementation = {
            .create_surface = createSurface,
            .create_region = nullptr,
        };
        auto *resource = wl_resource_create(client, &wl_compositor_interface, 1, id);
        wl_resource_set_implementation(resource, &implementation, data, nullptr);
    }

    static void createSurface(wl_client *client, wl_resource *compositor, uint32_t id)
    {
        static const struct wl_surface_interface implementation = [] {
            struct wl_surface_interface requests = {};
            requests.destroy = [](wl_client *, wl_resource *resource) {
                wl_resource_destroy(resource);
            };
            requests.commit = [](wl_client *, wl_resource *resource) {
                ++peerOf(resource)->surfaceCommits;
            };
            return requests;
        }();
        auto *resource = wl_resource_create(client, &wl_surface_interface, 1, id);
        wl_resource_set_implementation(resource, &implementation,
                                       peerOf(compositor), nullptr);
    }

    static void bindSeat(wl_client *client, void *data, uint32_t, uint32_t id)
    {
        static const struct wl_seat_interface implementation = {};
        auto *resource = wl_resource_create(client, &wl_seat_interface, 1, id);
        wl_resource_set_implementation(resource, &implementation, data, nullptr);
    }

    static void bindActivation(wl_client *client, void *data, uint32_t, uint32_t id)
    {
        static const struct xdg_activation_v1_interface implementation = {
            .destroy = [](wl_client *, wl_resource *resource) {
                ++peerOf(resource)->activationsDestroyed;
                wl_resource_destroy(resource);
            },
            .get_activation_token = createToken,
            .activate = nullptr,
        };
        auto *resource = wl_resource_create(client, &xdg_activation_v1_interface, 1, id);
        wl_resource_set_implementation(resource, &implementation, data, nullptr);
    }

    static void createToken(wl_client *client, wl_resource *activation, uint32_t id)
    {
        static const struct xdg_activation_token_v1_interface implementation = {
            .set_serial = [](wl_client *, wl_resource *resource, uint32_t serial,
                             wl_resource *seat) {
                peerOf(resource)->receivedSerial = serial;
                peerOf(resource)->receivedSeat = wl_resource_get_id(seat);
            },
            .set_app_id = [](wl_client *, wl_resource *, const char *) {},
            .set_surface = [](wl_client *, wl_resource *resource, wl_resource *surface) {
                peerOf(resource)->receivedSurface = wl_resource_get_id(surface);
            },
            .commit = [](wl_client *, wl_resource *resource) {
                ++peerOf(resource)->tokenCommits;
            },
            .destroy = [](wl_client *, wl_resource *resource) {
                ++peerOf(resource)->tokensDestroyed;
                wl_resource_destroy(resource);
            },
        };
        auto *peer = peerOf(activation);
        auto *resource =
            wl_resource_create(client, &xdg_activation_token_v1_interface, 1, id);
        peer->tokens.append(resource);
        wl_resource_set_implementation(resource, &implementation, peer,
            [](wl_resource *resource) { peerOf(resource)->tokens.removeAll(resource); });
    }
};

class TestRequester : public XdgActivationTokenRequester
{
public:
    explicit TestRequester(Peer &peer)
        : XdgActivationTokenRequester(peer.client, nullptr)
        , seat(peer.seat)
        , surface(peer.surface)
    {
    }
    wl_seat *seat;
    wl_surface *surface;

protected:
    wl_seat *inputSeat() const override { return seat; }
    quint32 inputSerial() const override { return 73; }
    wl_surface *surfaceForWindow(QWindow *) const override { return surface; }
};

class XdgActivationTest : public QObject
{
    Q_OBJECT

    template<typename Proxy>
    static uint32_t proxyId(Proxy *proxy)
    {
        return wl_proxy_get_id(reinterpret_cast<wl_proxy *>(proxy));
    }

private Q_SLOTS:
    void tokenIsRetiredBeforeItIsReported()
    {
        Peer peer;
        QVERIFY(peer.start());
        TestRequester requester(peer);
        QSignalSpy ready(&requester, &XdgActivationTokenRequester::tokenReady);
        QVERIFY(peer.settle());
        requester.requestToken(11, nullptr);
        QVERIFY(peer.settle());
        QCOMPARE(peer.tokenCommits, 1);
        QCOMPARE(peer.receivedSerial, 73u);
        QCOMPARE(peer.receivedSeat, proxyId(peer.seat));
        QCOMPARE(peer.receivedSurface, proxyId(peer.surface));

        int destroyedAtReport = -1;
        connect(&requester, &XdgActivationTokenRequester::tokenReady, this, [&] {
            wl_display_flush(peer.client);
            peer.dispatchServer();
            destroyedAtReport = peer.tokensDestroyed;
        });
        xdg_activation_token_v1_send_done(peer.tokens.first(), "first");
        QVERIFY(peer.settle());
        QCOMPARE(destroyedAtReport, 1);
        QCOMPARE(ready.count(), 1);
        QCOMPARE(ready.first().at(0).toULongLong(), 11ull);
        QCOMPARE(ready.first().at(1).toString(), QStringLiteral("first"));

        requester.cancel();
        QVERIFY(peer.settle());
        QCOMPARE(peer.tokensDestroyed, 1);
    }

    void replacementDropsTheQueuedAnswer()
    {
        Peer peer;
        QVERIFY(peer.start());
        TestRequester requester(peer);
        QSignalSpy ready(&requester, &XdgActivationTokenRequester::tokenReady);
        QSignalSpy failed(&requester, &XdgActivationTokenRequester::failed);
        QVERIFY(peer.settle());
        requester.requestToken(12, nullptr);
        QVERIFY(peer.settle());
        xdg_activation_token_v1_send_done(peer.tokens.first(), "stale");
        QVERIFY(peer.queueEvents());
        requester.requestToken(13, nullptr);
        QVERIFY(wl_display_dispatch_pending(peer.client) >= 0);
        QVERIFY(peer.settle());
        QCOMPARE(ready.count(), 0);
        QCOMPARE(peer.tokensDestroyed, 1);
        QCOMPARE(peer.tokens.size(), 1);

        xdg_activation_token_v1_send_done(peer.tokens.first(), "current");
        QVERIFY(peer.settle());
        QCOMPARE(ready.count(), 1);
        QCOMPARE(ready.first().at(0).toULongLong(), 13ull);
        QCOMPARE(ready.first().at(1).toString(), QStringLiteral("current"));
        QCOMPARE(failed.count(), 0);
    }

    void cancelIsSilentAndRepeatable()
    {
        Peer peer;
        QVERIFY(peer.start());
        TestRequester requester(peer);
        QSignalSpy ready(&requester, &XdgActivationTokenRequester::tokenReady);
        QSignalSpy failed(&requester, &XdgActivationTokenRequester::failed);
        QVERIFY(peer.settle());
        requester.requestToken(14, nullptr);
        QVERIFY(peer.settle());
        xdg_activation_token_v1_send_done(peer.tokens.first(), "cancelled");
        QVERIFY(peer.queueEvents());
        requester.cancel();
        requester.cancel();
        QVERIFY(wl_display_dispatch_pending(peer.client) >= 0);
        QVERIFY(peer.settle());
        QCOMPARE(peer.tokensDestroyed, 1);
        QCOMPARE(ready.count(), 0);
        QCOMPARE(failed.count(), 0);
    }

    void removedGlobalFailsOnlyThePendingSerial()
    {
        Peer peer;
        QVERIFY(peer.start());
        TestRequester requester(peer);
        QSignalSpy ready(&requester, &XdgActivationTokenRequester::tokenReady);
        QSignalSpy failed(&requester, &XdgActivationTokenRequester::failed);
        QVERIFY(peer.settle());
        requester.requestToken(21, nullptr);
        QVERIFY(peer.settle());
        peer.removeActivation();
        xdg_activation_token_v1_send_done(peer.tokens.first(), "too late");
        QVERIFY(peer.settle());
        QCOMPARE(failed.count(), 1);
        QCOMPARE(failed.first().at(0).toULongLong(), 21ull);
        QCOMPARE(ready.count(), 0);
        QCOMPARE(peer.tokensDestroyed, 1);
        QCOMPARE(peer.activationsDestroyed, 1);

        requester.requestToken(22, nullptr);
        QCOMPARE(failed.count(), 2);
        QCOMPARE(failed.last().at(0).toULongLong(), 22ull);

        peer.announceActivation();
        QVERIFY(peer.settle());
        requester.requestToken(23, nullptr);
        QVERIFY(peer.settle());
        xdg_activation_token_v1_send_done(peer.tokens.first(), "rebound");
        QVERIFY(peer.settle());
        QCOMPARE(ready.count(), 1);
        QCOMPARE(ready.first().at(0).toULongLong(), 23ull);

        peer.removeActivation(); // idle: nothing to report
        QVERIFY(peer.settle());
        QCOMPARE(failed.count(), 2);
        QCOMPARE(peer.activationsDestroyed, 2);
    }

    void teardownDropsQueuedEventsAndKeepsBorrowedObjects()
    {
        Peer peer;
        QVERIFY(peer.start());
        auto requester = std::make_unique<TestRequester>(peer);
        int reports = 0;
        connect(requester.get(), &XdgActivationTokenRequester::tokenReady, this,
                [&] { ++reports; });
        connect(requester.get(), &XdgActivationTokenRequester::failed, this,
                [&] { ++reports; });
        QVERIFY(peer.settle());
        requester->requestToken(31, nullptr);
        QVERIFY(peer.settle());
        // One event for each listener that points at the requester.
        xdg_activation_token_v1_send_done(peer.tokens.first(), "after teardown");
        peer.removeActivation();
        peer.announceActivation();
        QVERIFY(peer.queueEvents());
        requester.reset();
        QVERIFY(wl_display_dispatch_pending(peer.client) >= 0);
        QVERIFY(peer.settle());
        QCOMPARE(reports, 0);
        QCOMPARE(peer.tokensDestroyed, 1);
        QCOMPARE(peer.activationsDestroyed, 1);

        wl_surface_commit(peer.surface);
        QVERIFY(peer.settle());
        QCOMPARE(peer.surfaceCommits, 1);
    }

    void receiverMayDeleteTheRequester()
    {
        Peer peer;
        QVERIFY(peer.start());
        auto *onReady = new TestRequester(peer);
        auto *onFailed = new TestRequester(peer);
        int deleted = 0;
        connect(onReady, &XdgActivationTokenRequester::tokenReady, this, [&] {
            delete onReady;
            ++deleted;
        });
        connect(onFailed, &XdgActivationTokenRequester::failed, this, [&] {
            delete onFailed;
            ++deleted;
        });
        QVERIFY(peer.settle());
        onReady->requestToken(41, nullptr);
        QVERIFY(peer.settle());
        xdg_activation_token_v1_send_done(peer.tokens.first(), "delete");
        QVERIFY(peer.settle());
        QCOMPARE(deleted, 1);
        onFailed->requestToken(42, nullptr);
        QVERIFY(peer.settle());
        peer.removeActivation();
        QVERIFY(peer.settle());
        QCOMPARE(deleted, 2);
        QCOMPARE(peer.tokensDestroyed, 2);
        QCOMPARE(peer.activationsDestroyed, 2);
    }

    void missingInputsFailAtOnce()
    {
        XdgActivationTokenRequester withoutWayland; // offscreen: no display
        QSignalSpy noDisplay(&withoutWayland, &XdgActivationTokenRequester::failed);
        withoutWayland.requestToken(51, nullptr);
        withoutWayland.cancel();
        QCOMPARE(noDisplay.count(), 1);
        QCOMPARE(noDisplay.first().at(0).toULongLong(), 51ull);

        Peer peer;
        QVERIFY(peer.start());
        TestRequester requester(peer);
        QSignalSpy failed(&requester, &XdgActivationTokenRequester::failed);
        QVERIFY(peer.settle());
        requester.surface = nullptr;
        requester.requestToken(52, nullptr);
        requester.surface = peer.surface;
        requester.seat = nullptr;
        requester.requestToken(53, nullptr);
        QCOMPARE(failed.count(), 2);
        QCOMPARE(failed.at(0).at(0).toULongLong(), 52ull);
        QCOMPARE(failed.at(1).at(0).toULongLong(), 53ull);
        QVERIFY(peer.settle());
        QCOMPARE(peer.tokenCommits, 0);
    }
};

QTEST_MAIN(XdgActivationTest)
#include "xdg-activation.moc"
