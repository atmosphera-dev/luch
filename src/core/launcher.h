#pragma once

#include <QObject>
#include <QStringList>

#include "target.h"

class QTimer;
class QWindow;

namespace Luch {

class FocusTokenRequester;
class LauncherBackend;
class Transport;

class Launcher : public QObject
{
    Q_OBJECT

public:
    explicit Launcher(LauncherBackend &backend, QObject *parent = nullptr);

    void setTarget(const Target &target);
    // The presented URL (variant selection) replaces the raw target in
    // %u/%U expansion and transports — launch is always "what you
    // see". Empty = fall back to the raw target form.
    Q_INVOKABLE void setPresentedUrl(const QString &url);
    void setActivationSource(FocusTokenRequester *requester,
                             QWindow *window);
    void setTransport(Transport *transport);
    bool launchPending() const;

    Q_INVOKABLE bool launch(const QString &execLine,
                            const QString &desktopId = QString());
    Q_INVOKABLE void copyToClipboard(const QString &text);

Q_SIGNALS:
    void applicationLaunchStarted();
    void launched();
    void launchFailed(const QString &message);
    void copied();

private:
    void startLaunch(const QString &program, const QStringList &args,
                     const QString &desktopId, const QString &profile);
    void proceedPending(const QString &token);
    void doLaunch(const QString &program, const QStringList &args,
                  const QString &token);
    void finishLaunch(bool ok, const QString &error);

    LauncherBackend &m_backend;
    Target m_target;
    QString m_presentedUrl;
    FocusTokenRequester *m_activationRequester = nullptr;
    QWindow *m_activationWindow = nullptr;
    Transport *m_transport = nullptr;
    QTimer *m_activationTimer = nullptr;
    QString m_pendingProgram;
    QStringList m_pendingArgs;
    QString m_pendingDesktopId;
    QString m_pendingProfile;
    bool m_pendingActivation = false;
    bool m_proceeded = false;
    bool m_applicationPending = false;
    int m_openRequests = 0;
};

} // namespace Luch
