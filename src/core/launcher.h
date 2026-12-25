#pragma once

#include <QObject>
#include <QPointer>
#include <QQueue>

#include <memory>

#include "launchrequest.h"
#include "target.h"

class QTimer;
class QWindow;

namespace Luch {

class FocusTokenRequester;
class LauncherBackend;
class Transport;

// Runs accepted launches one at a time, in the order the user asked for them.
class Launcher : public QObject
{
    Q_OBJECT

public:
    // Without a transport every launch goes to the backend.
    explicit Launcher(LauncherBackend &backend,
                      std::unique_ptr<Transport> transport = {},
                      QObject *parent = nullptr);
    ~Launcher() override;

    // The target the next launch() is about. identity must not be 0.
    void setTarget(const Target &target, quint64 identity);
    void clearTarget();
    // The presented URL (variant selection) replaces the raw target in
    // %u/%U expansion and transports — launch is always "what you
    // see". Empty = fall back to the raw target form.
    Q_INVOKABLE void setPresentedUrl(const QString &url);
    void setActivationSource(FocusTokenRequester *requester,
                             QWindow *window);

    // True from an accepted launch until idle().
    bool isBusy() const;
    // A launch was accepted and its result is not known yet.
    bool hasOutstanding() const;

    // Captures the launch and returns whether it was accepted. Ignored without
    // a target, or while a launch of the same target is still outstanding.
    Q_INVOKABLE bool launch(const QString &execLine,
                            const QString &desktopId = QString(),
                            bool dbusActivatable = false);
    Q_INVOKABLE void copyToClipboard(const QString &text);

Q_SIGNALS:
    void launched(quint64 identity);
    void launchFailed(quint64 identity, const QString &message);
    // After either result when another program was asked to come up: it may
    // have the focus now, or still take it.
    void focusMayHaveMoved();
    void idle();
    void copied();

private:
    bool hasOutstanding(quint64 identity) const;
    void startNext();
    void proceedPending(quint64 serial, const QString &token);
    void abandonActivation();
    void dispatchActive(const QString &token, bool allowTransports);
    void completeDelivery(quint64 serial, const QString &token, bool accepted);
    void finishLaunch(quint64 serial, bool ok, const QString &error);
    void settle();
    void reportFailure(quint64 identity, const QString &message);

    LauncherBackend &m_backend;
    Target m_target;
    quint64 m_targetIdentity = 0;
    QString m_presentedUrl;
    QPointer<FocusTokenRequester> m_activationRequester;
    QPointer<QWindow> m_activationWindow;
    // Ours, so it cannot go away while a launch waits for its answer.
    std::unique_ptr<Transport> m_transport;
    QTimer *m_activationTimer = nullptr;
    QQueue<std::shared_ptr<const LaunchRequest>> m_waiting;
    std::shared_ptr<const LaunchRequest> m_active;
    quint64 m_nextSerial = 1;
    bool m_awaitingToken = false;
    bool m_settling = false; // result reported, next step still to come
};

} // namespace Luch
