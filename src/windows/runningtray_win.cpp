#include "runningtray_win.h"

#include "channel.h"
#include "lineexchange.h"
#include "runtimepaths.h"

#include <QDeadlineTimer>
#include <QDebug>
#include <QLocalServer>
#include <QLocalSocket>
#include <QThread>

namespace Luch {

namespace {

const QString kOpenSettings = QStringLiteral("open settings");

// What became of one attempt to reach the tray.
Handoff askTray(int limitMs)
{
    QLocalSocket tray;
    if (Platform::connectToOwner(tray, trayChannelName(), limitMs)
        != Platform::Connection::Made)
        return Handoff::Closed;
    switch (Platform::identifyOwner(tray)) {
    case Platform::ChannelOwner::ThisUser: // which may come to the front now
        break;
    case Platform::ChannelOwner::SomebodyElse:
        return Handoff::Unanswered;
    case Platform::ChannelOwner::Gone:
        return Handoff::Closed;
    }
    const Handoff handoff = handOver(tray, kOpenSettings.toUtf8() + '\n', limitMs);
    tray.abort(); // waits for nothing
    return handoff;
}

} // namespace

QString trayChannelName()
{
    return Platform::channelName() + QStringLiteral("-tray");
}

std::unique_ptr<QLocalServer> listenAsTray(const std::function<void()> &open)
{
    auto server = std::make_unique<QLocalServer>();
    Platform::protectChannel(*server);
    answerLines(*server, [open](const QString &line) {
        if (line == kOpenSettings)
            open();
    });
    if (server->listen(trayChannelName()))
        return server;
    qWarning().noquote() << "luch: a second start cannot reach this tray:"
                         << server->errorString();
    return nullptr;
}

RunningTray openRunningTray(const std::function<bool()> &takeItsPlace, int limitMs)
{
    const QDeadlineTimer limit(limitMs);
    for (;;) {
        switch (askTray(int(limit.remainingTime()))) {
        case Handoff::Received:
            return RunningTray::Opened;
        case Handoff::Unanswered:
            return RunningTray::Unanswered;
        case Handoff::Closed:
            break;
        }
        if (takeItsPlace())
            return RunningTray::Ended;
        if (limit.hasExpired())
            return RunningTray::Unanswered;
        QThread::msleep(20);
    }
}

} // namespace Luch
