#include "chromiumtransport.h"

#include <QLoggingCategory>

#include <string>
#include <utility>
#include <vector>

#include "chromiumsocket.h"

Q_DECLARE_LOGGING_CATEGORY(luchTransport)

namespace Luch {

ChromiumTransport::ChromiumTransport(QObject *parent)
    : QObject(parent)
{
    m_worker.setMaxThreadCount(1);
}

ChromiumTransport::~ChromiumTransport()
{
    // The worker posts its result to us, so it must end while we still exist.
    // A result that is already posted is dropped with this object.
    m_worker.clear();
    m_worker.waitForDone();
}

void ChromiumTransport::setReplyTimeout(int milliseconds)
{
    m_replyTimeout = milliseconds;
}

void ChromiumTransport::open(const QString &userDataDirectory,
                             const QString &workingDirectory,
                             const QStringList &arguments,
                             DeliveryCallback done)
{
    std::vector<std::string> argv;
    for (const QString &argument : arguments)
        argv.push_back(argument.toStdString());

    // Everything the worker reads is its own copy.
    m_worker.start([this, directory = userDataDirectory.toStdString(),
                    cwd = workingDirectory.toStdString(),
                    argv = std::move(argv), timeout = m_replyTimeout,
                    done = std::move(done)] {
        const bool accepted =
            ChromiumSocket::notifyRunningInstance(directory, cwd, argv, timeout)
            == ChromiumSocket::Result::Acked;
        QMetaObject::invokeMethod(
            this,
            [accepted, done] {
                qCDebug(luchTransport)
                    << (accepted ? "chromium socket transport routed target"
                                 : "chromium socket transport: no ACK, falling "
                                   "back to CLI");
                done(accepted); // last: it may delete us
            },
            Qt::QueuedConnection);
    });
}

} // namespace Luch
