#include "chromiumsocket.h"
#include "dbustransport.h"
#include "launcher.h"
#include "pickersession.h"
#include "queue.h"
#include "recording-backend.h"
#include "transport_linux.h"
#include "xdgactivation.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QDir>
#include <QFile>
#include <QKeyEvent>
#include <QPointer>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>
#include <QWindow>
#include <QtEndian>
#include <QtTest>
#include <qpa/qwindowsysteminterface.h>

#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <functional>
#include <memory>
#include <semaphore>
#include <thread>
#include <utility>

using namespace Luch;

namespace {

const QString url = QStringLiteral("https://selected.example/a%2Fb?x=1");
const QString application = QStringLiteral("org.example.LuchBrowser");
const QString epiphany = QStringLiteral("org.gnome.Epiphany");
const QString accepted = QStringLiteral("accepted");
const QString declined = QStringLiteral("declined");

std::string readToEnd(int fd)
{
    std::string bytes;
    char buffer[4096];
    for (;;) {
        const ssize_t size = recv(fd, buffer, sizeof(buffer), 0);
        if (size < 0 && errno == EINTR)
            continue;
        if (size <= 0)
            return bytes;
        bytes.append(buffer, size_t(size));
    }
}

// A running Chromium. As the real one does, it listens in a short directory of
// its own, linked from the profile and vouched for by a cookie; the lock names
// a live process, so a client that wants to retry is free to.
class ChromiumPeer
{
public:
    enum Behaviour {
        Acknowledge,
        HoldReply, // acknowledges each message once release() allows it
        GoingAway,
        WrongReply,
        NeverReply,
        CloseMidMessage
    };
    enum Start { Listening, NotYetListening };

    explicit ChromiumPeer(const QString &profile, Behaviour behaviour = Acknowledge,
                          Start start = Listening)
        : m_behaviour(behaviour)
    {
        const QString socketPath = m_directory.filePath(QStringLiteral("SingletonSocket"));
        const QByteArray path = QFile::encodeName(socketPath);
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        if (!m_directory.isValid() || path.size() >= qsizetype(sizeof(address.sun_path)))
            return;
        std::memcpy(address.sun_path, path.constData(), size_t(path.size()));
        m_listener = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        ready = QDir().mkpath(profile)
            && bind(m_listener, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0
            && relink(path, profile + QStringLiteral("/SingletonSocket"))
            && relink("cookie", profile + QStringLiteral("/SingletonCookie"))
            && relink("host-" + QByteArray::number(getpid()),
                      profile + QStringLiteral("/SingletonLock"))
            && setCookie("cookie") && (start == NotYetListening || startListening());
    }

    ~ChromiumPeer() { stop(); }

    bool startListening()
    {
        if (listen(m_listener, 4) != 0)
            return false;
        m_thread = std::thread([this] { serve(); });
        return true;
    }

    // As a hung browser: nothing accepts, and the queue takes no more clients.
    bool fillQueue()
    {
        if (listen(m_listener, 0) != 0)
            return false;
        sockaddr_un address{};
        socklen_t size = sizeof(address);
        if (getsockname(m_listener, reinterpret_cast<sockaddr *>(&address), &size) != 0)
            return false;
        for (int i = 0; i < 16; ++i) {
            const int client = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
            if (client < 0)
                return false;
            m_unanswered.append(client);
            if (connect(client, reinterpret_cast<sockaddr *>(&address), size) != 0)
                return errno == EAGAIN;
        }
        return false;
    }

    void release() { m_permits.release(); }

    // The profile expects "cookie"; anything else is another process's socket.
    bool setCookie(const QByteArray &cookie)
    {
        return relink(cookie, m_directory.filePath(QStringLiteral("SingletonCookie")));
    }

    // One entry for each connection: what arrived on it. Ends the peer.
    QList<QByteArray> stop()
    {
        if (m_thread.joinable()) {
            shutdown(m_listener, SHUT_RDWR); // wakes accept()
            release();
            m_thread.join();
        }
        for (const int client : std::as_const(m_unanswered))
            close(client);
        m_unanswered.clear();
        if (m_listener >= 0)
            close(m_listener);
        m_listener = -1;
        return m_messages;
    }

    bool ready = false;
    std::atomic<int> received{0}; // messages read to their end

private:
    static bool relink(const QByteArray &target, const QString &link)
    {
        const QByteArray path = QFile::encodeName(link);
        unlink(path.constData());
        return symlink(target.constData(), path.constData()) == 0;
    }

    void serve()
    {
        for (;;) {
            const int client = accept(m_listener, nullptr, nullptr);
            if (client < 0 && errno == EINTR)
                continue;
            if (client < 0)
                return;
            if (m_behaviour == CloseMidMessage) {
                char first = 0;
                recv(client, &first, 1, 0);
                m_messages.append(QByteArray(1, first));
                close(client);
                continue;
            }
            m_messages.append(QByteArray::fromStdString(readToEnd(client)));
            ++received;
            if (m_behaviour == HoldReply)
                m_permits.acquire();
            if (m_behaviour == NeverReply) {
                m_unanswered.append(client); // stays open, as a hung browser's would
                continue;
            }
            const QByteArray reply = m_behaviour == GoingAway ? "SHUTDOWN"
                : m_behaviour == WrongReply                   ? "WHAT"
                                                              : "ACK";
            send(client, reply.constData(), size_t(reply.size()), MSG_NOSIGNAL);
            close(client);
        }
    }

    QTemporaryDir m_directory{QDir::tempPath() + QStringLiteral("/c-XXXXXX")};
    Behaviour m_behaviour;
    int m_listener = -1;
    QList<QByteArray> m_messages; // these two are the thread's until it is joined
    QList<int> m_unanswered;
    std::counting_semaphore<> m_permits{0};
    std::thread m_thread;
};

// A D-Bus application that answers only when the test says so.
class HeldApplication : public QDBusVirtualObject
{
public:
    explicit HeldApplication(const QString &name)
        : m_name(name)
        , m_path('/' + QString(name).replace('.', '/'))
    {
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, name);
        ready = bus.isConnected()
            && bus.registerVirtualObject(m_path, this)
            && bus.registerService(name);
    }
    ~HeldApplication() override { leave(); }

    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &) override
    {
        calls.append(message);
        return true;
    }

    // Answers the oldest call that still waits.
    void answer(const QString &how)
    {
        const QDBusMessage call = calls.at(m_answered++);
        if (how == QLatin1String("leave"))
            leave(); // the bus then answers for it
        else if (how == QLatin1String("accept"))
            QDBusConnection(m_name).send(call.createReply());
        else
            QDBusConnection(m_name).send(call.createErrorReply(
                how == QLatin1String("refuse") ? QDBusError::Failed : QDBusError::NoReply,
                how));
    }

    QStringList members() const
    {
        QStringList names;
        for (const QDBusMessage &call : calls)
            names << call.member();
        return names;
    }

    bool ready = false;
    QList<QDBusMessage> calls;

private:
    void leave()
    {
        // First, as the connection closes on a thread of its own.
        QDBusConnection(m_name).unregisterObject(m_path);
        QDBusConnection::disconnectFromBus(m_name);
    }

    QString m_name;
    QString m_path;
    qsizetype m_answered = 0;
};

// The production routing and transports. Commands are recorded, not started.
class TransportLauncher : public RecordingBackend, public Launcher
{
public:
    TransportLauncher()
        : TransportLauncher(new LinuxTransport)
    {
    }

    LinuxTransport &transport; // the launcher owns it

    // Runs only the transports, and tells what they reported.
    QString outcome(const LaunchRequest &request, const QString &token)
    {
        struct Report {
            int calls = 0;
            bool accepted = false;
            QThread *thread = nullptr;
        };
        const auto report = std::make_shared<Report>();
        transport.open(request, token, [report](bool taken) {
            ++report->calls;
            report->accepted = taken;
            report->thread = QThread::currentThread();
        });
        if (report->calls != 0)
            return QStringLiteral("reported from inside the call");
        if (!QTest::qWaitFor([report] { return report->calls > 0; }, 30000))
            return QStringLiteral("no report");
        QCoreApplication::processEvents(); // a second report would follow
        if (report->calls != 1 || report->thread != thread())
            return QStringLiteral("reported twice or on another thread");
        return report->accepted ? accepted : declined;
    }

private:
    explicit TransportLauncher(LinuxTransport *owned)
        : Launcher(static_cast<RecordingBackend &>(*this),
                   std::unique_ptr<Transport>(owned))
        , transport(*owned)
    {
    }
};

class KeyWindow : public QWindow
{
public:
    std::function<void(QKeyEvent *)> onKey;

protected:
    void keyPressEvent(QKeyEvent *event) override { onKey(event); }
};

// The picker as main.cpp wires it, with the keys of Main.qml that act on
// targets.
struct LivePicker
{
    TargetQueue queue;
    XdgActivationTokenRequester requester; // offscreen: fails at once, no token
    KeyWindow window;
    TransportLauncher launcher;
    PickerSession session{&queue, &launcher};
    QStringList log;
    QList<quint64> launched;

    LivePicker(const TrustedLayout &layout, const QStringList &urls)
    {
        launcher.transport.setTrustedLayout(layout);
        launcher.setActivationSource(&requester, &window);
        window.onKey = [this](QKeyEvent *event) {
            const bool shift = event->modifiers() == Qt::ShiftModifier;
            if (event->key() == Qt::Key_Escape && shift)
                queue.clear();
            else if (event->key() == Qt::Key_Escape)
                queue.removeCurrent();
            else if (event->key() == Qt::Key_Right && shift)
                queue.moveCursor(1);
        };
        QObject::connect(&queue, &TargetQueue::currentChanged, &launcher, [this] {
            if (const Target *target = queue.current())
                launcher.setTarget(*target, queue.currentId());
            else
                launcher.clearTarget();
        });
        QObject::connect(&launcher, &Launcher::launched, &launcher,
                         [this](quint64 identity) { launched << identity; });
        QObject::connect(&session, &PickerSession::showRequested, &launcher, [this] {
            window.show();
            log << QStringLiteral("show");
        });
        QObject::connect(&session, &PickerSession::hideRequested, &launcher, [this] {
            window.hide();
            log << QStringLiteral("hide");
        });
        QObject::connect(&session, &PickerSession::finished, &launcher, [this](int code) {
            log << QStringLiteral("finished %1").arg(code);
        });
        for (const QString &raw : urls) {
            Target target;
            target.raw = target.urlForm = raw;
            queue.append(queue.reserveIdentity(), target, {});
        }
        session.start();
    }

    bool launch(const char *exec, const QString &desktopId = {})
    {
        launcher.setPresentedUrl(queue.currentRaw());
        return launcher.launch(QString::fromLatin1(exec), desktopId, !desktopId.isEmpty());
    }

    // Queued like a key from the compositor, so an event loop that leaves out
    // user input would not deliver it.
    void press(Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
    {
        QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::AsynchronousDelivery>(
            &window, QEvent::KeyPress, key, modifiers);
    }
};

std::atomic<int> interruptions{0};

} // namespace

class MozillaReceiver : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mozilla.firefox")

public:
    QList<QByteArray> payloads;

public Q_SLOTS:
    void OpenURL(const QByteArray &payload) { payloads.append(payload); }
};

class ApplicationReceiver : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Application")

public:
    QList<QStringList> opened;
    QVariantMap platformData;

public Q_SLOTS:
    void Open(const QStringList &uris, const QVariantMap &data)
    {
        opened.append(uris);
        platformData = data;
    }
};

class TransportProtocolsTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;
    QString m_root;
    TransportLauncher m_launcher;

    QString path(const QString &relative) const { return m_root + '/' + relative; }

    TrustedLayout layout() const
    {
        TrustedLayout layout;
        layout.programDirectories = packagedProgramDirectories(m_root);
        layout.systemConfig = path("etc");
        return layout;
    }

    LaunchRequest request(QString exec) const
    {
        LaunchIntent intent;
        intent.presentedUrl = url;
        intent.execLine = exec.replace(QStringLiteral("%r"), m_root);
        intent.workingDirectory = QStringLiteral("/intent");
        intent.environment.insert(QStringLiteral("HOME"), path("home"));
        intent.environment.insert(QStringLiteral("PATH"), path("usr/bin"));
        return *buildLaunchRequest(intent);
    }

    // launch() captures this process's own environment.
    auto scratchEnvironment() const
    {
        auto restore = qScopeGuard([home = qgetenv("HOME"), search = qgetenv("PATH"),
                                    config = qgetenv("XDG_CONFIG_HOME")] {
            qputenv("HOME", home);
            qputenv("PATH", search);
            if (!config.isNull())
                qputenv("XDG_CONFIG_HOME", config);
        });
        qputenv("HOME", QFile::encodeName(path("home")));
        qputenv("PATH", QFile::encodeName(path("usr/bin")));
        qunsetenv("XDG_CONFIG_HOME");
        return restore;
    }

    // [argc][offsets] cwd NUL argv0 NUL ... as nsUnixRemoteServer reads it.
    static QStringList decodeMozilla(const QByteArray &payload)
    {
        const auto number = [&payload](qsizetype index) {
            return qsizetype(qFromLittleEndian<quint32>(payload.constData() + 4 * index));
        };
        if (payload.size() < 4 || payload.size() < 4 * (number(0) + 1))
            return {};
        QStringList result{QString::fromUtf8(payload.constData() + 4 * (number(0) + 1))};
        for (qsizetype i = 1; i <= number(0); ++i) {
            if (number(i) >= payload.size())
                return {};
            result << QString::fromUtf8(payload.constData() + number(i));
        }
        return result;
    }

private Q_SLOTS:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        m_root = QDir(m_dir->path()).canonicalPath();
        m_launcher.transport.setTrustedLayout(layout());
        QVERIFY(QDir().mkpath(path("usr/bin")));
        for (const char *name : {"chromium", "brave", "firefox"}) {
            QFile program(path(QStringLiteral("usr/bin/") + QLatin1String(name)));
            QVERIFY(program.open(QIODevice::WriteOnly));
            QVERIFY(program.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
        }
    }

    void onlyTheNamedChromiumReceivesTheCompleteArgv()
    {
        ChromiumPeer chromium(path("home/.config/chromium"));
        ChromiumPeer brave(path("home/.config/BraveSoftware/Brave-Browser"));
        QVERIFY(chromium.ready);
        QVERIFY(brave.ready);
        QCOMPARE(m_launcher.outcome(
                     request("brave --incognito --profile-directory=\"Profile 1\" -- %u"),
                     QStringLiteral("the-token")),
                 accepted);
        const QByteArrayList expected{"START", "/intent", "brave",
                                      "--xdg-activation-token=the-token", "--incognito",
                                      "--profile-directory=Profile 1", "--", url.toUtf8()};
        const QList<QByteArray> messages = brave.stop();
        QCOMPARE(messages.size(), 1);
        QCOMPARE(messages.first().split('\0'), expected);
        QCOMPARE(chromium.stop(), QList<QByteArray>{});
    }

    void unreachableChromiumDeclines()
    {
        ChromiumPeer chromium(path("home/.config/chromium"));
        QVERIFY(chromium.ready);
        QCOMPARE(m_launcher.outcome(request("brave %u"), {}), declined); // not running
        QCOMPARE(m_launcher.outcome(request("chromium --app=%u"), {}), declined);
        QCOMPARE(chromium.stop(), QList<QByteArray>{});
    }

    void onlyAnUnsentMessageMayBeRetried()
    {
        using ChromiumSocket::mayRetry;
        using ChromiumSocket::Result;
        QVERIFY(mayRetry({Result::Failed, false}));
        QVERIFY(!mayRetry({Result::Failed, true}));
        QVERIFY(!mayRetry({Result::NotRunning, false}));
        QVERIFY(!mayRetry({Result::NotRunning, true}));
        QVERIFY(!mayRetry({Result::Acked, true}));
    }

    void aSentMessageIsNeverRepeated_data()
    {
        using ChromiumSocket::Result;
        QTest::addColumn<int>("behaviour");
        QTest::addColumn<int>("result");
        QTest::newRow("acknowledged") << int(ChromiumPeer::Acknowledge) << int(Result::Acked);
        QTest::newRow("going away") << int(ChromiumPeer::GoingAway) << int(Result::NotRunning);
        QTest::newRow("wrong reply") << int(ChromiumPeer::WrongReply) << int(Result::Failed);
        QTest::newRow("no reply") << int(ChromiumPeer::NeverReply) << int(Result::Failed);
        QTest::newRow("closed mid-message")
            << int(ChromiumPeer::CloseMidMessage) << int(Result::Failed);
    }

    void aSentMessageIsNeverRepeated()
    {
        QFETCH(int, behaviour);
        QFETCH(int, result);
        ChromiumPeer peer(path("profile"), ChromiumPeer::Behaviour(behaviour));
        QVERIFY(peer.ready);
        int waits = 0;
        // Only the peer that never replies waits this long.
        const int timeout = behaviour == ChromiumPeer::NeverReply ? 100 : 30000;
        QCOMPARE(int(ChromiumSocket::notifyRunningInstance(
                     path("profile").toStdString(), "/",
                     {"chromium", std::string(30 * 1024, 'x')}, timeout, [&] { ++waits; })),
                 result);
        QCOMPARE(waits, 0);
        QCOMPARE(peer.stop().size(), 1);
    }

    void aPeerThatListensLateIsStillReached()
    {
        ChromiumPeer peer(path("profile"), ChromiumPeer::Acknowledge,
                          ChromiumPeer::NotYetListening);
        QVERIFY(peer.ready);
        int waits = 0;
        QCOMPARE(ChromiumSocket::notifyRunningInstance(
                     path("profile").toStdString(), "/", {"chromium"}, 30000,
                     [&] {
                         if (++waits == 2)
                             QVERIFY(peer.startListening());
                     }),
                 ChromiumSocket::Result::Acked);
        QCOMPARE(waits, 2);
        QCOMPARE(peer.stop().size(), 1);
    }

    void aStaleCookieIsRetriedWithoutSending()
    {
        ChromiumPeer peer(path("profile"));
        QVERIFY(peer.ready);
        QVERIFY(peer.setCookie("other"));
        int waits = 0;
        QCOMPARE(ChromiumSocket::notifyRunningInstance(
                     path("profile").toStdString(), "/", {"chromium"}, 30000,
                     [&] {
                         ++waits;
                         QVERIFY(peer.setCookie("cookie"));
                     }),
                 ChromiumSocket::Result::Acked);
        QCOMPARE(waits, 1);
        QCOMPARE(peer.stop().size(), 1);
    }

    // The whole launch: one message, then the original command, once.
    void anUnansweredLaunchRunsTheCommandOnce_data()
    {
        QTest::addColumn<int>("behaviour");
        QTest::newRow("no reply") << int(ChromiumPeer::NeverReply);
        QTest::newRow("closed mid-message") << int(ChromiumPeer::CloseMidMessage);
    }

    void anUnansweredLaunchRunsTheCommandOnce()
    {
        QFETCH(int, behaviour);
        ChromiumPeer peer(path("home/.config/chromium"), ChromiumPeer::Behaviour(behaviour));
        QVERIFY(peer.ready);
        const auto environment = scratchEnvironment();
        XdgActivationTokenRequester requester; // offscreen: fails at once, no token
        QWindow window;
        TransportLauncher launcher;
        launcher.transport.setTrustedLayout(layout());
        launcher.setActivationSource(&requester, &window);
        Target target;
        target.raw = url;
        launcher.setTarget(target, 1);
        QSignalSpy launched(&launcher, &Launcher::launched);
        QVERIFY(launcher.launch(QStringLiteral("chromium --incognito %u")));
        QCOMPARE(launched.size(), 0);
        QTRY_COMPARE(launched.size(), 1);
        QCOMPARE(launcher.commands.size(), 1);
        QCOMPARE(launcher.commands.first().request.program, QStringLiteral("chromium"));
        QCOMPARE(launcher.commands.first().request.arguments, (QStringList{"--incognito", url}));
        QCOMPARE(peer.stop().size(), 1);
    }

    void aFullQueueIsGivenUp()
    {
        ChromiumPeer peer(path("profile"), ChromiumPeer::NeverReply,
                          ChromiumPeer::NotYetListening);
        QVERIFY(peer.ready);
        QVERIFY(peer.fillQueue());
        int waits = 0;
        QCOMPARE(ChromiumSocket::notifyRunningInstance(
                     path("profile").toStdString(), "/", {"chromium"}, 50, [&] { ++waits; }),
                 ChromiumSocket::Result::Failed);
        QCOMPARE(waits, 3); // nothing was sent, so each retry is allowed
    }

    void overlongMessageIsNeverSent()
    {
        ChromiumPeer peer(path("profile"));
        QVERIFY(peer.ready);
        const std::string directory = path("profile").toStdString();
        const std::string longest(32 * 1024 - 8, 'x'); // "START", "/", two NULs
        QCOMPARE(ChromiumSocket::notifyRunningInstance(directory, "/", {longest + 'x'}, 5000),
                 ChromiumSocket::Result::Failed);
        QCOMPARE(ChromiumSocket::notifyRunningInstance(directory, "/", {longest}, 5000),
                 ChromiumSocket::Result::Acked);
        const auto messages = peer.stop();
        QCOMPARE(messages.size(), 1);
        QCOMPARE(messages.first().size(), 32 * 1024);
    }

    void peerClosingMidWriteFailsWithoutASignal()
    {
        int sockets[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) == 0);
        // The default action would end this process.
        struct sigaction original{};
        struct sigaction fatal{};
        fatal.sa_handler = SIG_DFL;
        QVERIFY(sigaction(SIGPIPE, &fatal, &original) == 0);
        std::thread peer([fd = sockets[1]] {
            char byte;
            recv(fd, &byte, 1, 0); // the write has started
            close(fd);
        });
        // More than the socket buffers hold, so the write cannot finish first.
        const bool sent =
            ChromiumSocket::sendMessage(sockets[0], std::string(16 * 1024 * 1024, 'x'));
        peer.join();
        sigaction(SIGPIPE, &original, nullptr);
        close(sockets[0]);
        QVERIFY(!sent);
    }

    void signalsOnlyDelayTheExchange()
    {
        int sockets[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) == 0);
        struct sigaction original{};
        struct sigaction counting{};
        counting.sa_handler = [](int) { ++interruptions; }; // no SA_RESTART
        QVERIFY(sigaction(SIGUSR1, &counting, &original) == 0);
        interruptions = 0;
        const std::string message(4 * 1024 * 1024, 'x');
        size_t received = 0;
        std::thread peer([&, client = pthread_self()] {
            char buffer[16 * 1024];
            while (received < message.size()) {
                pthread_kill(client, SIGUSR1);
                const ssize_t size = recv(sockets[1], buffer, sizeof(buffer), 0);
                if (size <= 0)
                    return;
                received += size_t(size);
            }
            for (int i = 0; i < 100; ++i)
                pthread_kill(client, SIGUSR1);
            send(sockets[1], "ACK", 3, MSG_NOSIGNAL);
        });
        const bool sent = ChromiumSocket::sendMessage(sockets[0], message);
        const std::string reply = ChromiumSocket::receiveReply(sockets[0], 30000);
        close(sockets[0]);
        peer.join();
        close(sockets[1]);
        sigaction(SIGUSR1, &original, nullptr);
        QVERIFY(sent);
        QCOMPARE(received, message.size());
        QCOMPARE(reply, std::string("ACK"));
        QVERIFY(interruptions > 0);
    }

    void silentOrClosedPeerGivesNoReply()
    {
        int sockets[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) == 0);
        QCOMPARE(ChromiumSocket::receiveReply(sockets[0], 0), std::string());
        close(sockets[1]);
        QCOMPARE(ChromiumSocket::receiveReply(sockets[0], 5000), std::string());
        close(sockets[0]);
    }

    void onlyTheChosenMozillaProfileReceivesTheCompleteArgv()
    {
        const auto launch = request("firefox --profile %r/work --private-window %u");
        QVERIFY(QDir().mkpath(path("work")));
        QVERIFY(QDir().mkpath(path("other")));
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus,
                                                 QStringLiteral("firefox"));
        QVERIFY(bus.isConnected());
        MozillaReceiver receiver;
        QVERIFY(bus.registerObject(QStringLiteral("/org/mozilla/firefox/Remote"), &receiver,
                                   QDBusConnection::ExportAllSlots));
        const QString other = mozillaBusName("firefox", path("other"));
        const QString chosen = mozillaBusName("firefox", path("work"));
        QVERIFY(bus.registerService(other));
        QCOMPARE(m_launcher.outcome(launch, QStringLiteral("the-token")), declined);
        QCOMPARE(receiver.payloads.size(), 0);

        QVERIFY(bus.registerService(chosen));
        QCOMPARE(m_launcher.outcome(launch, QStringLiteral("the-token")), accepted);
        QCOMPARE(receiver.payloads.size(), 1);
        QCOMPARE(decodeMozilla(receiver.payloads.first()),
                 (QStringList{"/intent", "firefox STARTUP_TOKEN=the-token", "--profile",
                              path("work"), "--private-window", url}));
        QCOMPARE(m_launcher.outcome(request("firefox %u"), {}), declined);
        QCOMPARE(receiver.payloads.size(), 1);
        bus.unregisterService(chosen);
        bus.unregisterService(other);
        bus.unregisterObject(QStringLiteral("/org/mozilla/firefox/Remote"));
        QDBusConnection::disconnectFromBus(QStringLiteral("firefox"));
    }

    void bareUrlGoesOnlyToADeclaredApplication()
    {
        const QString name = application;
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus,
                                                 QStringLiteral("application"));
        QVERIFY(bus.isConnected());
        ApplicationReceiver receiver;
        QVERIFY(bus.registerObject(QStringLiteral("/org/example/LuchBrowser"), &receiver,
                                   QDBusConnection::ExportAllSlots));
        QVERIFY(bus.registerService(name));
        auto launch = request("example-browser %u");
        launch.desktopId = name;
        QCOMPARE(m_launcher.outcome(launch, {}), declined);
        launch.dbusActivatable = true;
        QCOMPARE(m_launcher.outcome(launch, QStringLiteral("the-token")), accepted);
        QCOMPARE(receiver.opened, QList<QStringList>{QStringList{url}});
        QCOMPARE(receiver.platformData.value(QStringLiteral("activation-token")).toString(),
                 QStringLiteral("the-token"));
        launch.arguments.prepend(QStringLiteral("--private"));
        QCOMPARE(m_launcher.outcome(launch, {}), declined);
        QCOMPARE(receiver.opened.size(), 1);
        bus.unregisterService(name);
        bus.unregisterObject(QStringLiteral("/org/example/LuchBrowser"));
        QDBusConnection::disconnectFromBus(QStringLiteral("application"));
    }

    void onlyAnAnswerCountsAsARefusal_data()
    {
        QTest::addColumn<int>("error");
        QTest::addColumn<bool>("refused");
        QTest::newRow("failed") << int(QDBusError::Failed) << true;
        QTest::newRow("no such method") << int(QDBusError::UnknownMethod) << true;
        QTest::newRow("no such interface") << int(QDBusError::UnknownInterface) << true;
        QTest::newRow("no reply") << int(QDBusError::NoReply) << false;
        QTest::newRow("timeout") << int(QDBusError::Timeout) << false;
        QTest::newRow("timed out") << int(QDBusError::TimedOut) << false;
        QTest::newRow("disconnected") << int(QDBusError::Disconnected) << false;
    }

    void onlyAnAnswerCountsAsARefusal()
    {
        QFETCH(int, error);
        QFETCH(bool, refused);
        QCOMPARE(refusedByApplication(QDBusMessage::createError(
                     QDBusError::ErrorType(error), QStringLiteral("reason"))),
                 refused);
        QVERIFY(!refusedByApplication(QDBusMessage()));
    }

    void aHeldReplyLeavesThePickerUsable_data()
    {
        QTest::addColumn<bool>("chromium");
        QTest::newRow("D-Bus") << false;
        QTest::newRow("Chromium socket") << true;
    }

    void aHeldReplyLeavesThePickerUsable()
    {
        QFETCH(bool, chromium);
        const auto environment = scratchEnvironment();
        HeldApplication peer(application);
        ChromiumPeer browser(path("home/.config/chromium"), ChromiumPeer::HoldReply);
        QVERIFY(peer.ready);
        QVERIFY(browser.ready);
        LivePicker picker(layout(), {"https://a.example/", "https://b.example/"});
        picker.launcher.transport.setChromiumReplyTimeout(30000);
        const auto launch = [&] {
            return chromium ? picker.launch("chromium %u")
                            : picker.launch("example-browser %u", application);
        };
        const auto requests = [&] {
            return chromium ? int(browser.received) : int(peer.calls.size());
        };
        const auto accept = [&] {
            if (chromium)
                browser.release();
            else
                peer.answer(QStringLiteral("accept"));
        };

        QVERIFY(launch());
        QTRY_COMPARE(requests(), 1);
        QVERIFY(!launch()); // a repeat on the same target
        picker.press(Qt::Key_Right, Qt::ShiftModifier);
        QTRY_COMPARE(picker.queue.currentRaw(), QStringLiteral("https://b.example/"));
        QVERIFY(launch());
        picker.press(Qt::Key_Escape, Qt::ShiftModifier);
        QTRY_COMPARE(picker.log, (QStringList{"show", "hide"}));
        QCOMPARE(requests(), 1); // b waits for a
        QVERIFY(picker.launched.isEmpty());

        accept();
        QTRY_COMPARE(requests(), 2);
        QCOMPARE(picker.launched, QList<quint64>{1});
        QCOMPARE(picker.log, (QStringList{"show", "hide"}));
        accept();
        QTRY_COMPARE(picker.log, (QStringList{"show", "hide", "finished 0"}));
        QCOMPARE(picker.launched, (QList<quint64>{1, 2}));
        QVERIFY(picker.launcher.commands.isEmpty());
    }

    void escapeDuringAnUnansweredCallStillDeliversOnce()
    {
        const auto environment = scratchEnvironment();
        HeldApplication peer(application);
        QVERIFY(peer.ready);
        LivePicker picker(layout(), {url});
        QVERIFY(picker.launch("example-browser %u", application));
        QTRY_COMPARE(peer.calls.size(), 1);
        picker.press(Qt::Key_Escape);
        QTRY_COMPARE(picker.log, (QStringList{"show", "hide"}));
        QVERIFY(picker.launcher.commands.isEmpty());
        peer.answer(QStringLiteral("no reply"));
        QTRY_COMPARE(picker.log, (QStringList{"show", "hide", "finished 0"}));
        QCOMPARE(picker.launcher.commands.size(), 1);
        QCOMPARE(picker.launcher.commands.first().request.arguments, QStringList{url});
        QCOMPARE(peer.calls.size(), 1);
    }

    void eachAnswerLeadsToOneDelivery_data()
    {
        QTest::addColumn<QStringList>("answers");
        QTest::addColumn<QStringList>("calls");
        QTest::addColumn<int>("commands");
        const QStringList open{"Open"};
        const QStringList both{"Open", "Activate"};
        QTest::newRow("opened") << QStringList{"accept"} << open << 0;
        QTest::newRow("activated") << QStringList{"refuse", "accept"} << both << 0;
        QTest::newRow("both refused") << QStringList{"refuse", "refuse"} << both << 1;
        // It may still open the link, so it is not asked a second way.
        QTest::newRow("Open unanswered") << QStringList{"no reply"} << open << 1;
        QTest::newRow("Activate unanswered") << QStringList{"refuse", "no reply"} << both << 1;
        QTest::newRow("left the bus") << QStringList{"leave"} << open << 1;
    }

    void eachAnswerLeadsToOneDelivery()
    {
        QFETCH(QStringList, answers);
        QFETCH(QStringList, calls);
        QFETCH(int, commands);
        const auto environment = scratchEnvironment();
        HeldApplication peer(epiphany);
        QVERIFY(peer.ready);
        LivePicker picker(layout(), {url});
        QVERIFY(picker.launch("example-browser %u", epiphany));
        for (qsizetype i = 0; i < answers.size(); ++i) {
            QTRY_COMPARE(peer.calls.size(), i + 1);
            QVERIFY(picker.launched.isEmpty());
            peer.answer(answers.at(i));
        }
        QTRY_COMPARE(picker.log, (QStringList{"show", "hide", "finished 0"}));
        QCOMPARE(picker.launched, QList<quint64>{1});
        QCOMPARE(picker.launcher.commands.size(), commands);
        QCOMPARE(peer.members(), calls);
    }

    void aDestroyedLauncherDropsAHeldDbusReply_data()
    {
        QTest::addColumn<bool>("openRefused");
        QTest::newRow("Open held") << false;
        QTest::newRow("Activate held") << true;
    }

    void aDestroyedLauncherDropsAHeldDbusReply()
    {
        QFETCH(bool, openRefused);
        HeldApplication peer(epiphany);
        QVERIFY(peer.ready);
        auto launch = request("example-browser %u");
        launch.desktopId = epiphany;
        launch.dbusActivatable = true;
        int dropped = 0;
        auto launcher = std::make_unique<TransportLauncher>();
        launcher->transport.open(launch, {}, [&dropped](bool) { ++dropped; });
        QTRY_COMPARE(peer.calls.size(), 1);
        if (openRefused) {
            peer.answer(QStringLiteral("refuse"));
            QTRY_COMPARE(peer.calls.size(), 2);
        }
        const qsizetype held = peer.calls.size();
        launcher.reset();
        peer.answer(QStringLiteral("accept"));

        // Replies arrive in order, so this one shows the late one has passed.
        int delivered = 0;
        TransportLauncher next;
        next.transport.open(launch, {}, [&delivered](bool) { ++delivered; });
        QTRY_COMPARE(peer.calls.size(), held + 1);
        peer.answer(QStringLiteral("accept"));
        QTRY_COMPARE(delivered, 1);
        QCOMPARE(dropped, 0);
    }

    void aDestroyedLauncherWaitsForItsChromiumExchange()
    {
        ChromiumPeer browser(path("home/.config/chromium"), ChromiumPeer::NeverReply);
        QVERIFY(browser.ready);
        int reports = 0;
        auto launcher = std::make_unique<TransportLauncher>();
        launcher->transport.setTrustedLayout(layout());
        launcher->transport.setChromiumReplyTimeout(100);
        launcher->transport.open(request("chromium %u"), {}, [&reports](bool) { ++reports; });
        QTRY_COMPARE(int(browser.received), 1);
        launcher.reset();
        QCoreApplication::processEvents();
        QCOMPARE(reports, 0);
        QCOMPARE(browser.stop().size(), 1);
    }

    void aReceiverMayDeleteTheLauncher_data()
    {
        aHeldReplyLeavesThePickerUsable_data();
    }

    // Its transports go with it, while one of them is still reporting.
    void aReceiverMayDeleteTheLauncher()
    {
        QFETCH(bool, chromium);
        const auto environment = scratchEnvironment();
        HeldApplication peer(application);
        ChromiumPeer browser(path("home/.config/chromium"));
        QVERIFY(peer.ready);
        QVERIFY(browser.ready);
        XdgActivationTokenRequester requester;
        QWindow window;
        const QPointer<TransportLauncher> launcher(new TransportLauncher);
        launcher->transport.setTrustedLayout(layout());
        launcher->setActivationSource(&requester, &window);
        Target target;
        target.raw = target.urlForm = url;
        launcher->setTarget(target, 1);
        connect(launcher.data(), &Launcher::launched, this,
                [launcher] { delete launcher.data(); });
        QVERIFY(launcher->launch(chromium ? QStringLiteral("chromium %u")
                                          : QStringLiteral("example-browser %u"),
                                 application, true));
        if (!chromium) {
            QTRY_COMPARE(peer.calls.size(), 1);
            peer.answer(QStringLiteral("accept"));
        }
        QTRY_VERIFY(launcher.isNull());
        QCoreApplication::processEvents();
    }
};

QTEST_MAIN(TransportProtocolsTest)
#include "transport-protocols.moc"
