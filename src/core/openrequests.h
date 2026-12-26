#pragma once

#include <QObject>
#include <QQueue>
#include <QStringList>

#include <functional>

namespace Luch {

// AppOpened: the user opened the app itself, for example from Finder or Explorer.
enum class LaunchReason { Shell, AppOpened, OpenRequest };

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
    // This process is the tray now, and shows its settings on openedAgain.
    virtual void trayStarted() {}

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

// Starts a picker with these links. Has to call settled once the picker cannot
// be overtaken any more, also if it did not start.
using PickerStarter = std::function<void(const QString &executable, const QStringList &links,
                                         const std::function<void()> &settled)>;
// Passes the links on to pickers in order: one picker starts at a time, with all
// links that wait by then. Ends with the context.
void relayOpenRequests(OpenRequests &requests, QObject &context,
                       const QString &executable, const PickerStarter &start);

} // namespace Luch
