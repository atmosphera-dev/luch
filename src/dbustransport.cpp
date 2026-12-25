#include "dbustransport.h"

#include "launchrequest.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusReply>
#include <QtEndian>

#include <utility>

Q_LOGGING_CATEGORY(luchTransport, "luch.transport")

namespace {

QStringList registeredBusNames()
{
    // Null when there is no session bus.
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    if (!bus)
        return {};
    const QDBusReply<QStringList> names = bus->registeredServiceNames();
    return names.isValid() ? names.value() : QStringList();
}

// Firefox/OpenURL payload (nsUnixRemoteServer::HandleCommandLine):
//   [argc:LE32][offset argv0:LE32]…[offset argvN:LE32]
//   <workingDir>\0<argv0>\0…\0<argvN>\0
// Offsets are byte positions from the buffer start.
QByteArray mozillaCommandLinePayload(const QString &workingDir,
                                    const QStringList &argv)
{
    QByteArray buf;
    const auto appendU32 = [&buf](quint32 value) {
        char raw[4];
        qToLittleEndian(value, raw);
        buf.append(raw, 4);
    };

    const quint32 argc = argv.size();
    appendU32(argc);

    quint32 position = 4u * (argc + 1u);
    position += workingDir.toUtf8().size() + 1;
    for (const QString &arg : argv) {
        appendU32(position);
        position += arg.toUtf8().size() + 1;
    }

    buf.append(workingDir.toUtf8());
    buf.append('\0');
    for (const QString &arg : argv) {
        buf.append(arg.toUtf8());
        buf.append('\0');
    }
    return buf;
}

bool applicationRunning(const QString &desktopId)
{
    return desktopId.contains(QLatin1Char('.'))
        && registeredBusNames().contains(desktopId);
}

QString applicationObjectPath(const QString &desktopId)
{
    return QStringLiteral("/")
        + desktopId.split(QLatin1Char('.')).join(QLatin1Char('/'));
}

QDBusMessage freeDesktopOpenCall(const QString &desktopId, const QString &url,
                                 const QString &activationToken)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        desktopId, applicationObjectPath(desktopId),
        QStringLiteral("org.freedesktop.Application"), QStringLiteral("Open"));
    call << QStringList{url};
    QVariantMap platformData;
    if (!activationToken.isEmpty())
        platformData.insert(QStringLiteral("activation-token"),
                            activationToken);
    call << platformData;
    return call;
}

bool takesGtkActivate(const QString &desktopId)
{
    return desktopId.contains(QLatin1String("epiphany"), Qt::CaseInsensitive);
}

// GTK/GApplication family (GNOME Web etc.): org.gtk.Application.Activate
// with the app's startup context in platform-data — this is how the app's
// own second-instance CLI remotes (GApplication machinery). GNOME Web
// carries URIs under "ephy-shell-startup-context": a{iv} entry
// CTX_ARGUMENTS(2) → variant(as[uris]); mode 0 = new tab.
QDBusMessage gtkActivateCall(const QString &desktopId, const QString &url,
                             const QString &workingDirectory,
                             const QString &activationToken)
{
    QVariantMap platformData;
    platformData.insert(QStringLiteral("cwd"),
                        workingDirectory.toUtf8() + '\0');
    if (!activationToken.isEmpty()) {
        // X11-interop key — Gtk merges X11 startup notifications and
        // xdg-activation (wayland-protocols x11-interoperation.rst).
        platformData.insert(QStringLiteral("desktop-startup-id"),
                            activationToken);
    }
    QDBusArgument ctx;
    ctx.beginMap(QMetaType::Int, qMetaTypeId<QDBusVariant>());
    ctx.beginMapEntry();
    ctx << 2; // CTX_ARGUMENTS
    ctx << QDBusVariant(QVariant::fromValue(QStringList{url}));
    ctx.endMapEntry();
    ctx.endMap();
    platformData.insert(QStringLiteral("ephy-shell-startup-context"),
                        QVariant::fromValue(ctx));

    QDBusMessage call = QDBusMessage::createMethodCall(
        desktopId, applicationObjectPath(desktopId),
        QStringLiteral("org.gtk.Application"), QStringLiteral("Activate"));
    call << platformData;
    return call;
}

// Logs the answer and returns whether the application took the call.
bool logAnswer(const char *call, const QString &busName,
               const QDBusMessage &reply)
{
    if (reply.type() == QDBusMessage::ErrorMessage) {
        qCWarning(luchTransport) << call << "failed:" << reply.errorMessage();
        return false;
    }
    qCDebug(luchTransport) << call << "accepted by" << busName;
    return true;
}

} // namespace

namespace Luch {

bool refusedByApplication(const QDBusMessage &reply)
{
    if (reply.type() != QDBusMessage::ErrorMessage)
        return false;
    switch (QDBusError(reply).type()) {
    case QDBusError::NoReply: // also our own timeout, or it left the bus
    case QDBusError::Timeout:
    case QDBusError::TimedOut:
    case QDBusError::Disconnected:
        return false;
    default:
        return true;
    }
}

DbusTransport::DbusTransport(QObject *parent)
    : QObject(parent)
{
}

void DbusTransport::send(const QDBusMessage &call, ReplyHandler answered)
{
    const QDBusPendingCall pending =
        QDBusConnection::sessionBus().asyncCall(call);
    if (pending.isFinished()) {
        // Without a connection a watcher would never report.
        QMetaObject::invokeMethod(
            this,
            [pending, answered = std::move(answered)] {
                answered(pending.reply());
            },
            Qt::QueuedConnection);
        return;
    }
    auto *watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [answered = std::move(answered)](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                answered(finished->reply()); // last: it may delete us
            });
}

void DbusTransport::openMozilla(const LaunchRequest &request,
                                const QString &application,
                                const QString &busName,
                                const QString &activationToken,
                                DeliveryCallback done)
{
    if (!registeredBusNames().contains(busName)) {
        qCDebug(luchTransport) << "mozilla transport: no bus name" << busName;
        declineLater(this, std::move(done));
        return;
    }

    // Firefox's own forwarder delivers the activation token in-band:
    // XDG_ACTIVATION_TOKEN env → " STARTUP_TOKEN=" appended to argv[0]
    // (nsAppRunner → nsDBusRemoteClient → nsGTKToolkit →
    // xdg_activation_v1.activate in the receiving instance).
    QString argv0 = request.program;
    if (!activationToken.isEmpty())
        argv0 += QStringLiteral(" STARTUP_TOKEN=%1").arg(activationToken);

    QDBusMessage call = QDBusMessage::createMethodCall(
        busName, QStringLiteral("/org/mozilla/%1/Remote").arg(application),
        QStringLiteral("org.mozilla.%1").arg(application),
        QStringLiteral("OpenURL"));
    call << mozillaCommandLinePayload(request.workingDirectory,
                                      QStringList{argv0} + request.arguments);
    send(call, [busName, done = std::move(done)](const QDBusMessage &reply) {
        done(logAnswer("mozilla transport: OpenURL", busName, reply));
    });
}

void DbusTransport::openUri(const LaunchRequest &request,
                            const QString &activationToken,
                            DeliveryCallback done)
{
    if (!applicationRunning(request.desktopId)) {
        qCDebug(luchTransport)
            << "fdo transport: no bus name" << request.desktopId;
        declineLater(this, std::move(done));
        return;
    }
    send(freeDesktopOpenCall(request.desktopId, request.selectedUrl,
                             activationToken),
         [this, request, activationToken,
          done = std::move(done)](const QDBusMessage &reply) {
             const bool accepted =
                 logAnswer("fdo transport: Open", request.desktopId, reply);
             if (!accepted && refusedByApplication(reply)
                 && takesGtkActivate(request.desktopId))
                 activateGtk(request, activationToken, done);
             else
                 done(accepted);
         });
}

void DbusTransport::activateGtk(const LaunchRequest &request,
                                const QString &activationToken,
                                DeliveryCallback done)
{
    // It may have quit since; the call would then start it over D-Bus.
    if (!applicationRunning(request.desktopId)) {
        qCDebug(luchTransport)
            << "gtk transport: no bus name" << request.desktopId;
        declineLater(this, std::move(done));
        return;
    }
    send(gtkActivateCall(request.desktopId, request.selectedUrl,
                         request.workingDirectory, activationToken),
         [name = request.desktopId,
          done = std::move(done)](const QDBusMessage &reply) {
             done(logAnswer("gtk transport: Activate", name, reply));
         });
}

} // namespace Luch
