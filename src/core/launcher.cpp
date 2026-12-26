#include "launcher.h"

#include <QClipboard>
#include <QDebug>
#include <QDir>
#include <QGuiApplication>
#include <QTimer>
#include <QWindow>

#include <algorithm>
#include <utility>

#include "focustoken.h"
#include "launcherbackend.h"
#include "transport.h"

namespace Luch {

Launcher::Launcher(LauncherBackend &backend,
                   std::unique_ptr<Transport> transport, QObject *parent)
    : QObject(parent)
    , m_backend(backend)
    , m_transport(std::move(transport))
    , m_activationTimer(new QTimer(this))
{
    m_activationTimer->setSingleShot(true);
    m_activationTimer->setInterval(200);
    connect(m_activationTimer, &QTimer::timeout, this,
            &Launcher::abandonActivation);
}

Launcher::~Launcher()
{
    if (m_awaitingToken && m_activationRequester) {
        disconnect(m_activationRequester, nullptr, this, nullptr);
        m_activationRequester->cancel();
    }
}

void Launcher::setTarget(const Target &target, quint64 identity)
{
    m_target = target;
    m_targetIdentity = identity;
}

void Launcher::clearTarget()
{
    setTarget(Target(), 0);
}

void Launcher::setPresentedUrl(const QString &url)
{
    m_presentedUrl = url;
}

void Launcher::setActivationSource(FocusTokenRequester *requester,
                                   QWindow *window)
{
    if (m_activationRequester)
        disconnect(m_activationRequester, nullptr, this, nullptr);
    if (m_activationWindow)
        disconnect(m_activationWindow, nullptr, this, nullptr);
    abandonActivation(); // a token from the old source can no longer arrive
    m_activationRequester = requester;
    m_activationWindow = window;
    if (!requester || !window)
        return;
    connect(requester, &FocusTokenRequester::tokenReady, this,
            &Launcher::proceedPending);
    connect(requester, &FocusTokenRequester::failed, this,
            [this](quint64 serial) { proceedPending(serial, QString()); });
    connect(requester, &QObject::destroyed, this, &Launcher::abandonActivation);
    connect(window, &QObject::destroyed, this, &Launcher::abandonActivation);
}

bool Launcher::isBusy() const
{
    return hasOutstanding() || m_settling;
}

bool Launcher::hasOutstanding() const
{
    return m_active || !m_waiting.isEmpty();
}

bool Launcher::hasOutstanding(quint64 identity) const
{
    if (m_active && m_active->targetIdentity == identity)
        return true;
    return std::any_of(m_waiting.cbegin(), m_waiting.cend(),
                       [identity](const auto &request) {
                           return request->targetIdentity == identity;
                       });
}

bool Launcher::launch(const QString &execLine, const QString &desktopId,
                      bool dbusActivatable)
{
    if (m_targetIdentity == 0 || hasOutstanding(m_targetIdentity))
        return false;

    LaunchIntent intent;
    intent.serial = m_nextSerial++;
    intent.targetIdentity = m_targetIdentity;
    intent.target = m_target;
    intent.presentedUrl = m_presentedUrl;
    intent.execLine = execLine;
    intent.desktopId = desktopId;
    intent.dbusActivatable = dbusActivatable;
    intent.application = m_backend.isApplication(execLine);
    intent.activate = m_activationRequester != nullptr;
    intent.workingDirectory = QDir::currentPath();
    intent.environment = m_backend.childEnvironment();

    QString error;
    auto request = buildLaunchRequest(intent, &error);
    if (!request) {
        reportFailure(intent.targetIdentity, error);
        return false;
    }
    m_waiting.enqueue(
        std::make_shared<const LaunchRequest>(std::move(*request)));
    startNext();
    return true;
}

void Launcher::startNext()
{
    if (m_active || m_settling || m_waiting.isEmpty())
        return;
    m_active = m_waiting.dequeue();
    if (!m_activationRequester || !m_activationWindow) {
        dispatchActive(QString(), false);
        return;
    }
    m_awaitingToken = true;
    m_activationTimer->start();
    m_activationRequester->requestToken(m_active->serial, m_activationWindow);
}

void Launcher::proceedPending(quint64 serial, const QString &token)
{
    if (!m_awaitingToken || m_active->serial != serial)
        return;
    m_awaitingToken = false;
    m_activationTimer->stop();
    dispatchActive(token, true);
}

// Timeout, or the requester or window went away: launch without a token.
void Launcher::abandonActivation()
{
    if (!m_awaitingToken)
        return;
    if (m_activationRequester)
        m_activationRequester->cancel();
    proceedPending(m_active->serial, QString());
}

void Launcher::dispatchActive(const QString &token, bool allowTransports)
{
    const auto request = m_active;
    if (!allowTransports || !m_transport || request->application) {
        completeDelivery(request->serial, token, false);
        return;
    }
    // m_active stays set until the answer, so anything asked for meanwhile
    // waits its turn.
    m_transport->open(*request, token,
                      [self = QPointer<Launcher>(this),
                       serial = request->serial, token](bool accepted) {
                          if (self)
                              self->completeDelivery(serial, token, accepted);
                      });
}

void Launcher::completeDelivery(quint64 serial, const QString &token,
                                bool accepted)
{
    if (!m_active || m_active->serial != serial)
        return;
    if (accepted) {
        finishLaunch(serial, true, {});
        return;
    }
    const auto request = m_active;
    m_backend.open(*request, token,
                   [self = QPointer<Launcher>(this),
                    serial](bool ok, const QString &error) {
                       if (self)
                           self->finishLaunch(serial, ok, error);
                   });
}

void Launcher::finishLaunch(quint64 serial, bool ok, const QString &error)
{
    if (!m_active || m_active->serial != serial)
        return;
    const auto request = std::exchange(m_active, nullptr);
    m_settling = true;
    // Queued before reporting: a receiver may delete us.
    QTimer::singleShot(0, this, &Launcher::settle);
    const QPointer<Launcher> self(this);
    if (ok)
        Q_EMIT launched(request->targetIdentity);
    else
        reportFailure(request->targetIdentity, error);
    if (self && (ok || request->application))
        Q_EMIT focusMayHaveMoved();
}

void Launcher::settle()
{
    m_settling = false;
    if (m_waiting.isEmpty())
        Q_EMIT idle();
    else
        startNext();
}

void Launcher::reportFailure(quint64 identity, const QString &message)
{
    // Logged too: the target may already be dismissed, with no error line left.
    qWarning().noquote() << "luch:" << message;
    Q_EMIT launchFailed(identity, message);
}

void Launcher::copyToClipboard(const QString &text)
{
    // A key press can still reach the hidden picker, which presents no URL.
    if (text.isEmpty())
        return;
    QGuiApplication::clipboard()->setText(text);
    if (!m_backend.persistClipboard(text)) {
        reportFailure(m_targetIdentity, QStringLiteral(
            "Not copied: another program is using the clipboard. Try again."));
        return;
    }
    Q_EMIT copied();
}

} // namespace Luch
