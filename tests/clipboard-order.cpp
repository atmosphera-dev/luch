#include "launcher.h"
#include "launcherbackend.h"
#include "platform.h"
#include "transport.h"

#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QtTest>

#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#include <unistd.h>

#include <wayland-client.h>
#include <wayland-server.h>

namespace {

void ignoreRelease(wl_client *, wl_resource *resource)
{
    wl_resource_destroy(resource);
}

// A compositor end with a seat and a clipboard. It notes which process set the
// selection, in the order the requests arrive.
class Clipboard
{
public:
    Clipboard()
        : m_display(wl_display_create())
    {
        wl_display_init_shm(m_display);
        wl_global_create(m_display, &wl_seat_interface, 5, this, bindSeat);
        wl_global_create(m_display, &wl_data_device_manager_interface, 3, this, bindManager);
        m_name = wl_display_add_socket_auto(m_display);
        m_thread = std::thread([this] { wl_display_run(m_display); });
    }

    const char *name() const { return m_name; }

    std::vector<pid_t> waitForSelections(size_t count)
    {
        std::unique_lock lock(m_mutex);
        m_arrived.wait_for(lock, std::chrono::seconds(30),
                           [&] { return m_owners.size() >= count; });
        return m_owners;
    }

private:
    static void bindSeat(wl_client *client, void *, uint32_t version, uint32_t id)
    {
        using Request = void (*)(wl_client *, wl_resource *, uint32_t);
        static const struct {
            Request pointer, keyboard, touch;
            void (*release)(wl_client *, wl_resource *);
        } requests = {nullptr, nullptr, nullptr, ignoreRelease};
        auto *seat = wl_resource_create(client, &wl_seat_interface, int(version), id);
        wl_resource_set_implementation(seat, &requests, nullptr, nullptr);
        wl_resource_post_event(seat, WL_SEAT_CAPABILITIES, 0u);
    }

    static void bindManager(wl_client *client, void *self, uint32_t version, uint32_t id)
    {
        static const struct {
            void (*createSource)(wl_client *, wl_resource *, uint32_t);
            void (*getDevice)(wl_client *, wl_resource *, uint32_t, wl_resource *);
        } requests = {createSource, getDevice};
        auto *manager =
            wl_resource_create(client, &wl_data_device_manager_interface, int(version), id);
        wl_resource_set_implementation(manager, &requests, self, nullptr);
    }

    static void createSource(wl_client *client, wl_resource *manager, uint32_t id)
    {
        static const struct {
            void (*offer)(wl_client *, wl_resource *, const char *);
            void (*destroy)(wl_client *, wl_resource *);
            void (*setActions)(wl_client *, wl_resource *, uint32_t);
        } requests = {[](wl_client *, wl_resource *, const char *) {}, ignoreRelease,
                      [](wl_client *, wl_resource *, uint32_t) {}};
        auto *source = wl_resource_create(client, &wl_data_source_interface,
                                          wl_resource_get_version(manager), id);
        wl_resource_set_implementation(source, &requests, nullptr, nullptr);
    }

    static void getDevice(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *)
    {
        static const struct {
            void (*startDrag)(wl_client *, wl_resource *, wl_resource *, wl_resource *,
                              wl_resource *, uint32_t);
            void (*setSelection)(wl_client *, wl_resource *, wl_resource *, uint32_t);
            void (*release)(wl_client *, wl_resource *);
        } requests = {nullptr, setSelection, ignoreRelease};
        auto *device = wl_resource_create(client, &wl_data_device_interface,
                                          wl_resource_get_version(manager), id);
        wl_resource_set_implementation(device, &requests, wl_resource_get_user_data(manager),
                                       nullptr);
    }

    static void setSelection(wl_client *client, wl_resource *device, wl_resource *, uint32_t)
    {
        auto *self = static_cast<Clipboard *>(wl_resource_get_user_data(device));
        pid_t pid = 0;
        wl_client_get_credentials(client, &pid, nullptr, nullptr);
        {
            const std::lock_guard lock(self->m_mutex);
            self->m_owners.push_back(pid);
        }
        self->m_arrived.notify_all();
    }

    wl_display *const m_display;
    const char *m_name = nullptr;
    std::thread m_thread; // runs until the process ends
    std::mutex m_mutex;
    std::condition_variable m_arrived;
    std::vector<pid_t> m_owners;
};

// What wl-copy does first: connect and take the selection.
int standInForWlCopy()
{
    struct Globals {
        wl_seat *seat = nullptr;
        wl_data_device_manager *manager = nullptr;
    } globals;
    static const wl_registry_listener listener = {
        [](void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t) {
            auto *found = static_cast<Globals *>(data);
            if (qstrcmp(interface, wl_seat_interface.name) == 0)
                found->seat = static_cast<wl_seat *>(
                    wl_registry_bind(registry, name, &wl_seat_interface, 1));
            else if (qstrcmp(interface, wl_data_device_manager_interface.name) == 0)
                found->manager = static_cast<wl_data_device_manager *>(
                    wl_registry_bind(registry, name, &wl_data_device_manager_interface, 1));
        },
        [](void *, wl_registry *, uint32_t) {}};
    wl_display *display = wl_display_connect(nullptr);
    if (!display)
        return 1;
    wl_registry_add_listener(wl_display_get_registry(display), &listener, &globals);
    wl_display_roundtrip(display);
    if (!globals.seat || !globals.manager)
        return 1;
    wl_data_device_set_selection(
        wl_data_device_manager_get_data_device(globals.manager, globals.seat),
        wl_data_device_manager_create_data_source(globals.manager), 0);
    return wl_display_roundtrip(display) < 0;
}

} // namespace

using namespace Luch;

// The last selection wins, and the picker's dies with the picker.
class ClipboardOrderTest : public QObject
{
    Q_OBJECT

public:
    explicit ClipboardOrderTest(Clipboard &clipboard) : m_clipboard(clipboard) {}

private Q_SLOTS:
    void wlCopyTakesOverFromThePicker()
    {
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("wayland"));
        QTemporaryDir bin;
        QFile script(bin.filePath(QStringLiteral("wl-copy")));
        QVERIFY(script.open(QIODevice::WriteOnly));
        const QByteArray self = QFile::encodeName(QCoreApplication::applicationFilePath());
        script.write("#!/bin/sh\nexec '" + QByteArray(self).replace("'", "'\\''")
                     + "' --stand-in-for-wl-copy\n");
        script.close();
        QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("PATH", QFile::encodeName(bin.path()) + ':' + qgetenv("PATH"));

        const auto backend = Platform::createLauncherBackend();
        Launcher launcher(*backend);
        // More than once: Qt's threads can still be busy with the start, and send
        // the first request by chance.
        for (size_t copies = 0; copies < 6; copies += 2) {
            launcher.copyToClipboard(QStringLiteral("https://a.example/%1").arg(copies));
            // The event loop does not run meanwhile, as in a picker that a busy
            // machine holds up right here.
            m_clipboard.waitForSelections(copies + 1);
            QCoreApplication::processEvents();
            const std::vector<pid_t> owners = m_clipboard.waitForSelections(copies + 2);
            QCOMPARE(owners.size(), copies + 2);
            QCOMPARE(owners.at(copies), getpid());
            QVERIFY(owners.at(copies + 1) != getpid());
        }
    }

private:
    Clipboard &m_clipboard;
};

int main(int argc, char *argv[])
{
    if (argc == 2 && qstrcmp(argv[1], "--stand-in-for-wl-copy") == 0)
        return standInForWlCopy();
    QTemporaryDir runtime;
    qputenv("XDG_RUNTIME_DIR", QFile::encodeName(runtime.path()));
    auto *clipboard = new Clipboard; // its thread never ends
    qputenv("WAYLAND_DISPLAY", clipboard->name());
    int result = 1;
    {
        QGuiApplication app(argc, argv);
        ClipboardOrderTest test(*clipboard);
        result = QTest::qExec(&test, argc, argv);
    }
    runtime.remove();
    std::_Exit(result);
}

#include "clipboard-order.moc"
