#pragma once

#include <QLoggingCategory>
#include <QObject>
#include <QString>

#include <functional>

#include "delivery.h"

class QDBusMessage;

Q_DECLARE_LOGGING_CATEGORY(luchTransport)

namespace Luch {

struct LaunchRequest;

// D-Bus clients for talking to RUNNING browser instances:
//  - Mozilla remote: org.mozilla.<app>.<base64 profile>, OpenURL(ay)
//    (payload = the X-remote command-line blob per
//    toolkit/components/remote/nsUnixRemoteServer.cpp)
//  - org.freedesktop.Application.Open(as uris, a{sv} platform-data)
// The calls are asynchronous: an application may hold its reply for as long as
// the D-Bus timeout, and the picker must keep taking input meanwhile. Only the
// name lookup on the bus itself is synchronous.
class DbusTransport : public QObject
{
    Q_OBJECT

public:
    explicit DbusTransport(QObject *parent = nullptr);

    // Both accept when the running application took the request. A decline
    // leaves the caller to start the original command.

    // The instance that owns busName receives the complete argv.
    void openMozilla(const LaunchRequest &request, const QString &application,
                     const QString &busName, const QString &activationToken,
                     DeliveryCallback done);
    // Carries the URL only, so the command must hold nothing else.
    void openUri(const LaunchRequest &request, const QString &activationToken,
                 DeliveryCallback done);

private:
    using ReplyHandler = std::function<void(const QDBusMessage &reply)>;
    // answered runs once, later, unless we are destroyed first.
    void send(const QDBusMessage &call, ReplyHandler answered);
    void activateGtk(const LaunchRequest &request,
                     const QString &activationToken, DeliveryCallback done);
};

// True only when the application answered that it did not take the call.
// Without its answer it may have acted, or still act, on what we sent.
bool refusedByApplication(const QDBusMessage &reply);

} // namespace Luch
