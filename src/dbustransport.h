#pragma once

#include <QLoggingCategory>
#include <QObject>
#include <QString>

Q_DECLARE_LOGGING_CATEGORY(luchTransport)

namespace Luch {

struct LaunchRequest;

// D-Bus clients for talking to RUNNING browser instances:
//  - Mozilla remote: org.mozilla.<app>.<base64 profile>, OpenURL(ay)
//    (payload = the X-remote command-line blob per
//    toolkit/components/remote/nsUnixRemoteServer.cpp)
//  - org.freedesktop.Application.Open(as uris, a{sv} platform-data)
// Both calls block with a nested event loop (QDBus::BlockWithGui), so the
// picker stays responsive and the result is known synchronously.
class DbusTransport : public QObject
{
    Q_OBJECT

public:
    explicit DbusTransport(QObject *parent = nullptr);

    // Both return true when the running application accepted the request. A
    // decline leaves the caller to start the original command.

    // The instance that owns busName receives the complete argv.
    bool openMozilla(const LaunchRequest &request, const QString &application,
                     const QString &busName, const QString &activationToken);
    // Carries the URL only, so the command must hold nothing else.
    bool openUri(const LaunchRequest &request, const QString &activationToken);
};

} // namespace Luch
