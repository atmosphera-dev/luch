#pragma once

#include <QObject>
#include <QQueue>
#include <QStringList>

#include <functional>

namespace Luch {

enum class LaunchReason { Shell, Finder, OpenRequest };

class OpenRequests : public QObject
{
    Q_OBJECT

public:
    virtual LaunchReason launchReason() { return LaunchReason::Shell; }
    bool hasPending() const { return !m_pending.isEmpty(); }
    QString takeNext();
    QString waitForFirst();
    void submit(const QString &target);
    void beginDelivery();

Q_SIGNALS:
    void requestBuffered();
    void targetArrived(const QString &target);
    // The user opened the running app once more, for example from Finder.
    void openedAgain();

private:
    void deliver();

    QQueue<QString> m_pending;
    bool m_ready = false;
    bool m_draining = false;
};

using PickerStarter = std::function<bool(const QString &, const QStringList &)>;
bool relayOpenRequest(const QString &executable, const QString &target,
                      const PickerStarter &start);

} // namespace Luch
