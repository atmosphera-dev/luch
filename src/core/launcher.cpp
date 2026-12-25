#include "launcher.h"

#include "focustoken.h"
#include "launcherbackend.h"
#include "transport.h"

#include <QGuiApplication>
#include <QClipboard>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QWindow>

namespace Luch {

namespace {

QString targetForm(const Target &target, const QString &presentedUrl)
{
    if (!presentedUrl.isEmpty())
        return presentedUrl;
    return target.kind == Target::HtmlFile && !target.urlForm.isEmpty()
               ? target.urlForm
               : target.raw;
}

QString expandFieldCodes(const QString &token, const Target &target,
                         const QString &presentedUrl, bool &empty)
{
    QString out;
    out.reserve(token.size());
    for (int i = 0; i < token.size(); ++i) {
        const QChar ch = token.at(i);
        if (ch != QLatin1Char('%') || i + 1 >= token.size()) {
            out += ch;
            continue;
        }
        const QChar code = token.at(++i);
        switch (code.unicode()) {
        case 'u':
        case 'U':
            out += targetForm(target, presentedUrl);
            break;
        case 'f':
        case 'F':
            if (target.kind == Target::HtmlFile)
                out += target.path;
            break;
        case '%':
            out += QLatin1Char('%');
            break;
        case 'd':
        case 'D':
        case 'n':
        case 'N':
        case 'i':
        case 'c':
        case 'k':
        case 'v':
        case 'm':
            break;
        default:
            out += QLatin1Char('%');
            out += code;
            break;
        }
    }
    empty = out.isEmpty();
    return out;
}

} // namespace

Launcher::Launcher(LauncherBackend &backend, QObject *parent)
    : QObject(parent)
    , m_backend(backend)
    , m_activationTimer(new QTimer(this))
{
    m_activationTimer->setSingleShot(true);
    m_activationTimer->setInterval(200);
    connect(m_activationTimer, &QTimer::timeout, this,
            [this] { proceedPending(QString()); });
}

void Launcher::setTarget(const Target &target)
{
    m_target = target;
}

void Launcher::setPresentedUrl(const QString &url)
{
    m_presentedUrl = url;
}

void Launcher::setActivationSource(FocusTokenRequester *requester,
                                   QWindow *window)
{
    m_activationRequester = requester;
    m_activationWindow = window;
    if (!requester)
        return;
    connect(requester, &FocusTokenRequester::tokenReady, this,
            [this](const QString &token) { proceedPending(token); });
    connect(requester, &FocusTokenRequester::failed, this,
            [this] { proceedPending(QString()); });
}

void Launcher::setTransport(Transport *transport)
{
    m_transport = transport;
}

bool Launcher::launchPending() const
{
    return m_applicationPending || m_pendingActivation || m_openRequests > 0;
}

bool Launcher::launch(const QString &execLine, const QString &desktopId)
{
    if (m_applicationPending)
        return false;
    if (m_backend.isApplication(execLine)) {
        if (launchPending())
            return false;
        const QString url = targetForm(m_target, m_presentedUrl);
        m_applicationPending = true;
        Q_EMIT applicationLaunchStarted();
        startLaunch(execLine, {url}, desktopId, {});
        return true;
    }

    const QStringList tokens = QProcess::splitCommand(execLine);
    if (tokens.isEmpty()) {
        Q_EMIT launchFailed(QStringLiteral("Empty Exec line"));
        return false;
    }

    QString pinnedProfile;
    for (int i = 0; i < tokens.size(); ++i) {
        const QString token = tokens.at(i);
        if ((token == QLatin1String("-P") || token == QLatin1String("--profile"))
            && i + 1 < tokens.size()) {
            pinnedProfile = tokens.at(i + 1);
            break;
        }
    }

    QStringList expanded;
    expanded.reserve(tokens.size());
    for (const QString &token : tokens) {
        bool empty = false;
        const QString arg =
            expandFieldCodes(token, m_target, m_presentedUrl, empty);
        if (!empty)
            expanded.append(arg);
    }

    if (expanded.isEmpty()) {
        Q_EMIT launchFailed(QStringLiteral("Exec line has no program"));
        return false;
    }

    const QString program = expanded.takeFirst();
    startLaunch(program, expanded, desktopId, pinnedProfile);
    return true;
}

void Launcher::startLaunch(const QString &program, const QStringList &args,
                           const QString &desktopId, const QString &profile)
{
    if (!m_activationRequester || !m_activationWindow) {
        doLaunch(program, args, QString());
        return;
    }

    m_pendingProgram = program;
    m_pendingArgs = args;
    m_pendingDesktopId = desktopId;
    m_pendingProfile = profile;
    m_proceeded = false;
    m_pendingActivation = true;
    m_activationTimer->start();
    m_activationRequester->requestToken(m_activationWindow);
}

void Launcher::proceedPending(const QString &token)
{
    if (!m_pendingActivation || m_proceeded)
        return;
    m_proceeded = true;
    m_pendingActivation = false;
    m_activationTimer->stop();

    if (!m_applicationPending && m_transport && m_transport->openInRunningInstance(
                           m_pendingDesktopId, m_pendingProfile,
                           m_pendingProgram, targetForm(m_target, m_presentedUrl),
                           token)) {
        Q_EMIT launched();
        return;
    }
    doLaunch(m_pendingProgram, m_pendingArgs, token);
}

void Launcher::doLaunch(const QString &program, const QStringList &args,
                        const QString &token)
{
    ++m_openRequests;
    m_backend.open({program, args, token, m_activationRequester != nullptr},
                   [self = QPointer<Launcher>(this)](bool ok, const QString &error) {
                       if (self)
                           self->finishLaunch(ok, error);
                   });
}

void Launcher::finishLaunch(bool ok, const QString &error)
{
    --m_openRequests;
    m_applicationPending = false;
    if (ok)
        Q_EMIT launched();
    else
        Q_EMIT launchFailed(error);
}

void Launcher::copyToClipboard(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
    Q_EMIT copied();
    m_backend.persistClipboard(text);
}

} // namespace Luch
