#include "launcher.h"

#include <QClipboard>
#include <QDebug>
#include <QDir>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QWindow>

#include <algorithm>
#include <utility>
#include <vector>

#include "xdgactivation.h"
#include "dbustransport.h"
#include "chromiumsocket.h"

namespace Luch {

namespace {

QString pinnedProfile(const QStringList &arguments)
{
    for (int i = 0; i + 1 < arguments.size(); ++i) {
        if (arguments.at(i) == QLatin1String("-P")
            || arguments.at(i) == QLatin1String("--profile"))
            return arguments.at(i + 1);
    }
    return {};
}

} // namespace

Launcher::Launcher(QObject *parent)
    : QObject(parent)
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

void Launcher::setShellIntegrationRestore(bool wasSet, const QString &value)
{
    m_shellIntegrationWasSet = wasSet;
    m_shellIntegrationValue = value;
}

QProcessEnvironment Launcher::childEnvironment() const
{
    // LayerShellQt's useLayerShell() exports QT_WAYLAND_SHELL_INTEGRATION
    // into our own environment; launched Qt apps would inherit it and die.
    // Give children the pre-useLayerShell state, not blanket removal.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (m_shellIntegrationWasSet)
        env.insert(QStringLiteral("QT_WAYLAND_SHELL_INTEGRATION"),
                   m_shellIntegrationValue);
    else
        env.remove(QStringLiteral("QT_WAYLAND_SHELL_INTEGRATION"));
    return env;
}

void Launcher::setActivationSource(XdgActivationTokenRequester *requester,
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
    connect(requester, &XdgActivationTokenRequester::tokenReady, this,
            &Launcher::proceedPending);
    connect(requester, &XdgActivationTokenRequester::failed, this,
            [this](quint64 serial) { proceedPending(serial, QString()); });
    connect(requester, &QObject::destroyed, this, &Launcher::abandonActivation);
    connect(window, &QObject::destroyed, this, &Launcher::abandonActivation);
}

void Launcher::setDbusTransport(DbusTransport *transport)
{
    m_dbusTransport = transport;
}

bool Launcher::isBusy() const
{
    return m_active || m_settling || !m_waiting.isEmpty();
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
    intent.workingDirectory = QDir::currentPath();
    intent.environment = childEnvironment();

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
    // D-Bus transports run a nested event loop. m_active stays set across it,
    // so anything asked for meanwhile waits its turn.
    const auto request = m_active;
    const QPointer<Launcher> alive(this);
    const bool accepted = (allowTransports && tryTransports(*request, token))
        || (alive && startCli(*request, token));
    if (!alive)
        return;

    m_active.reset();
    m_settling = true;
    // Queued before reporting: a receiver may delete us.
    QTimer::singleShot(0, this, &Launcher::settle);
    if (accepted)
        Q_EMIT launched(request->targetIdentity);
    else
        reportFailure(request->targetIdentity,
                      QStringLiteral("Failed to start %1").arg(request->program));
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

bool Launcher::tryTransports(const LaunchRequest &request, const QString &token)
{
    if (request.desktopId.isEmpty())
        return false;

    QString mozillaApp;
    static const char *mozillaFamily[] = {"firefox", "thunderbird",
                                          "librewolf"};
    for (const char *app : mozillaFamily) {
        if (request.desktopId.contains(QLatin1String(app))) {
            mozillaApp = QLatin1String(app);
            break;
        }
    }

    if (m_dbusTransport) {
        if (m_dbusTransport->openUrl(mozillaApp,
                                     pinnedProfile(request.arguments),
                                     request.desktopId, request.selectedUrl,
                                     request.workingDirectory, token)) {
            qCDebug(luchTransport) << "dbus transport routed target";
            return true;
        }
        if (!mozillaApp.isEmpty())
            return false;
    } else if (!mozillaApp.isEmpty()) {
        return false;
    }

    static const char *chromiumFamily[] = {"chromium", "chrome", "brave"};
    bool isChromiumFamily = false;
    for (const char *app : chromiumFamily) {
        if (request.desktopId.contains(QLatin1String(app))) {
            isChromiumFamily = true;
            break;
        }
    }
    if (!isChromiumFamily)
        return false;

    const QStringList dirs = {
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
            + QStringLiteral("/chromium"),
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
            + QStringLiteral("/google-chrome"),
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
            + QStringLiteral("/BraveSoftware/Brave-Browser"),
    };
    std::vector<std::string> userDataDirs;
    for (const QString &dir : dirs)
        userDataDirs.push_back(dir.toStdString());

    std::vector<std::string> rawArgv = {request.program.toStdString()};
    if (!token.isEmpty())
        rawArgv.push_back("--xdg-activation-token=" + token.toStdString());
    rawArgv.push_back(request.selectedUrl.toStdString());

    const ChromiumSocket::Result result = ChromiumSocket::notifyRunningInstance(
        userDataDirs, request.workingDirectory.toStdString(), rawArgv, 1000);
    if (result != ChromiumSocket::Result::Acked) {
        qCDebug(luchTransport)
            << "chromium socket transport: no ACK, falling back to CLI";
        return false;
    }
    qCDebug(luchTransport) << "chromium socket transport routed target";
    return true;
}

bool Launcher::startCli(const LaunchRequest &request, const QString &token)
{
    // Detach the child's stdio from ours: launched browsers otherwise
    // inherit the terminal (polluting the prompt and holding the tty).
    QProcess proc;
    proc.setProgram(request.program);
    proc.setArguments(request.arguments);
    proc.setWorkingDirectory(request.workingDirectory);
    proc.setStandardInputFile(QProcess::nullDevice());
    proc.setStandardOutputFile(QProcess::nullDevice());
    proc.setStandardErrorFile(QProcess::nullDevice());
    QProcessEnvironment environment = request.environment;
    if (!token.isEmpty())
        environment.insert(QStringLiteral("XDG_ACTIVATION_TOKEN"), token);
    proc.setProcessEnvironment(environment);
    return proc.startDetached();
}

void Launcher::copyToClipboard(const QString &text)
{
    // A key press can still reach the hidden picker, which presents no URL.
    if (text.isEmpty())
        return;
    QGuiApplication::clipboard()->setText(text);
    Q_EMIT copied();
    // Wayland selections die with their owner; wl-copy daemonizes and
    // keeps the selection alive after we exit. Best effort only.
    const QString wlCopy =
        QStandardPaths::findExecutable(QStringLiteral("wl-copy"));
    if (!wlCopy.isEmpty()) {
        QProcess proc;
        proc.setProgram(wlCopy);
        proc.setArguments({text});
        proc.setStandardInputFile(QProcess::nullDevice());
        proc.setStandardOutputFile(QProcess::nullDevice());
        proc.setStandardErrorFile(QProcess::nullDevice());
        proc.setProcessEnvironment(childEnvironment());
        proc.startDetached();
    }
}

} // namespace Luch
