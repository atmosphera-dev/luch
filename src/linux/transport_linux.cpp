#include "transport.h"

#include "chromiumsocket.h"
#include "dbustransport.h"
#include "platform.h"

#include <QDir>
#include <QStandardPaths>

namespace Luch {

namespace {

class LinuxTransport final : public Transport
{
public:
    bool openInRunningInstance(const QString &desktopId, const QString &profile,
                               const QString &program, const QString &url,
                               const QString &token) override;

private:
    DbusTransport m_dbusTransport;
};

bool LinuxTransport::openInRunningInstance(const QString &desktopId,
                                           const QString &profile,
                                           const QString &program,
                                           const QString &url,
                                           const QString &token)
{
    if (desktopId.isEmpty())
        return false;

    QString mozillaApp;
    static const char *mozillaFamily[] = {"firefox", "thunderbird", "librewolf"};
    for (const char *app : mozillaFamily) {
        if (desktopId.contains(QLatin1String(app))) {
            mozillaApp = QLatin1String(app);
            break;
        }
    }

    if (m_dbusTransport.openUrl(mozillaApp, profile, desktopId, url, token)) {
        qCDebug(luchTransport) << "dbus transport routed target";
        return true;
    }
    if (!mozillaApp.isEmpty())
        return false;

    static const char *chromiumFamily[] = {"chromium", "chrome", "brave"};
    bool isChromiumFamily = false;
    for (const char *app : chromiumFamily) {
        if (desktopId.contains(QLatin1String(app))) {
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

    QStringList argv = {program};
    if (!token.isEmpty())
        argv << QStringLiteral("--xdg-activation-token=%1").arg(token);
    argv << url;
    std::vector<std::string> rawArgv;
    for (const QString &arg : argv)
        rawArgv.push_back(arg.toStdString());

    const ChromiumSocket::Result result = ChromiumSocket::notifyRunningInstance(
        userDataDirs, QDir::currentPath().toStdString(), rawArgv, 1000);
    if (result != ChromiumSocket::Result::Acked) {
        qCDebug(luchTransport)
            << "chromium socket transport: no ACK, falling back to CLI";
        return false;
    }
    qCDebug(luchTransport) << "chromium socket transport routed target";
    return true;
}

} // namespace

std::unique_ptr<Transport> Platform::createTransport()
{
    return std::make_unique<LinuxTransport>();
}

} // namespace Luch
