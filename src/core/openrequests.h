#pragma once

#include <QObject>
#include <QQueue>
#include <QStringList>

#include <functional>

namespace Luch {

// AppOpened: the user opened the app itself, for example from Finder or Explorer.
enum class LaunchReason { Shell, AppOpened, OpenRequest };

// What became of a tray that ran already when the user opened Luch again.
enum class RunningTray {
    Opened,    // it shows its settings
    Ended,     // this process is the tray now
    Unanswered // it is there but does not react
};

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
    // Another process is the tray. Asks it to show its settings, where the system
    // does not do that itself. takeItsPlace returns true once it has ended.
    virtual RunningTray openRunningTray(const std::function<bool()> &takeItsPlace)
    {
        Q_UNUSED(takeItsPlace);
        return RunningTray::Opened;
    }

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
