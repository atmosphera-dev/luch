#pragma once

#include <QObject>
#include <QStringList>
#include <QThreadPool>

#include "delivery.h"

namespace Luch {

// Runs the blocking exchange of chromiumsocket.h on a thread of its own.
class ChromiumTransport : public QObject
{
    Q_OBJECT

public:
    explicit ChromiumTransport(QObject *parent = nullptr);
    // Waits for an exchange that is still running; its own waits are bounded.
    ~ChromiumTransport() override;

    void setReplyTimeout(int milliseconds);

    // Hands the complete argv to the browser that owns userDataDirectory.
    void open(const QString &userDataDirectory, const QString &workingDirectory,
              const QStringList &arguments, DeliveryCallback done);

private:
    QThreadPool m_worker;
    int m_replyTimeout = 1000;
};

} // namespace Luch
