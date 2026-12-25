#pragma once

#include <QObject>
#include <QPointer>
#include <QProcessEnvironment>
#include <QQueue>

#include <memory>

#include "delivery.h"
#include "launchrequest.h"
#include "target.h"

class QTimer;
class QWindow;
class XdgActivationTokenRequester;

namespace Luch {

class ChromiumTransport;
class DbusTransport;

// Runs accepted launches one at a time, in the order the user asked for them.
class Launcher : public QObject
{
    Q_OBJECT

public:
    explicit Launcher(QObject *parent = nullptr);
    ~Launcher() override;

    // The target the next launch() is about. identity must not be 0.
    void setTarget(const Target &target, quint64 identity);
    void clearTarget();
    // The presented URL (variant selection) replaces the raw target in
    // %u/%U expansion and transports — launch is always "what you
    // see". Empty = fall back to the raw target form.
    Q_INVOKABLE void setPresentedUrl(const QString &url);
    void setShellIntegrationRestore(bool wasSet, const QString &value);
    void setActivationSource(XdgActivationTokenRequester *requester,
                             QWindow *window);
    // Test seams: a stand-in for /usr, /opt and /etc, and how long a
    // Chromium browser may take to answer.
    void setTrustedLayout(const TrustedLayout &layout);
    void setChromiumReplyTimeout(int milliseconds);

    // True from an accepted launch until idle().
    bool isBusy() const;

    // Captures the launch and returns whether it was accepted. Ignored without
    // a target, or while a launch of the same target is still outstanding.
    Q_INVOKABLE bool launch(const QString &execLine,
                            const QString &desktopId = QString(),
                            bool dbusActivatable = false);
    Q_INVOKABLE void copyToClipboard(const QString &text);

Q_SIGNALS:
    void launched(quint64 identity);
    void launchFailed(quint64 identity, const QString &message);
    void idle();
    void copied();

protected:
    // Test seams: hand over to a running browser, or start the command. The
    // hand-over only begins here; done follows the rules in delivery.h.
    virtual void tryTransports(const LaunchRequest &request,
                               const QString &token, DeliveryCallback done);
    virtual bool startCli(const LaunchRequest &request, const QString &token);

private:
    bool hasOutstanding(quint64 identity) const;
    void startNext();
    void proceedPending(quint64 serial, const QString &token);
    void abandonActivation();
    void dispatchActive(const QString &token, bool allowTransports);
    void completeDelivery(quint64 serial, const QString &token, bool accepted);
    void settle();
    void reportFailure(quint64 identity, const QString &message);
    QProcessEnvironment childEnvironment() const;

    Target m_target;
    quint64 m_targetIdentity = 0;
    QString m_presentedUrl;
    bool m_shellIntegrationWasSet = false;
    QString m_shellIntegrationValue;
    QPointer<XdgActivationTokenRequester> m_activationRequester;
    QPointer<QWindow> m_activationWindow;
    // Ours, so no transport can go away while a launch waits for its answer.
    std::unique_ptr<DbusTransport> m_dbusTransport;
    std::unique_ptr<ChromiumTransport> m_chromiumTransport;
    TrustedLayout m_trustedLayout;
    QTimer *m_activationTimer = nullptr;
    QQueue<std::shared_ptr<const LaunchRequest>> m_waiting;
    std::shared_ptr<const LaunchRequest> m_active;
    quint64 m_nextSerial = 1;
    bool m_awaitingToken = false;
    bool m_settling = false; // result reported, next step still to come
};

} // namespace Luch
