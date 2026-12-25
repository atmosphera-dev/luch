#include "launcherbackend.h"
#include "platform.h"

#include <LayerShellQt/Shell>
#include <QProcess>
#include <QStandardPaths>

namespace Luch {

namespace {

constexpr auto shellIntegration = "QT_WAYLAND_SHELL_INTEGRATION";
bool hadShellIntegration = false;
QString priorShellIntegration;

QProcessEnvironment childEnvironment(const QString &token)
{
    // Give children the pre-useLayerShell state, not blanket removal.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (hadShellIntegration)
        env.insert(QString::fromLatin1(shellIntegration), priorShellIntegration);
    else
        env.remove(QString::fromLatin1(shellIntegration));
    if (!token.isEmpty())
        env.insert(QStringLiteral("XDG_ACTIVATION_TOKEN"), token);
    return env;
}

bool startDetached(const LaunchCommand &command)
{
    // The child must not inherit or hold open the picker's terminal.
    QProcess proc;
    proc.setProgram(command.program);
    proc.setArguments(command.arguments);
    proc.setStandardInputFile(QProcess::nullDevice());
    proc.setStandardOutputFile(QProcess::nullDevice());
    proc.setStandardErrorFile(QProcess::nullDevice());
    proc.setProcessEnvironment(childEnvironment(command.activationToken));
    return proc.startDetached();
}

class LinuxLauncherBackend final : public LauncherBackend
{
public:
    void open(const LaunchCommand &command, Done done) override
    {
        const bool ok = startDetached(command);
        done(ok, ok ? QString()
                    : QStringLiteral("Failed to start %1").arg(command.program));
    }

    void persistClipboard(const QString &text) override
    {
        // Wayland selections die with their owner; wl-copy daemonizes and
        // keeps the selection alive after we exit. Best effort only.
        const QString wlCopy =
            QStandardPaths::findExecutable(QStringLiteral("wl-copy"));
        if (!wlCopy.isEmpty())
            startDetached({wlCopy, {text}, {}});
    }
};

} // namespace

namespace Platform {

void preAppInit()
{
    // LayerShellQt exports its shell integration in the picker environment.
    hadShellIntegration = qEnvironmentVariableIsSet(shellIntegration);
    priorShellIntegration = qEnvironmentVariable(shellIntegration);

#if defined(__GNUC__)
#    pragma GCC diagnostic push
#    pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
    LayerShellQt::Shell::useLayerShell();
#if defined(__GNUC__)
#    pragma GCC diagnostic pop
#endif
}

std::unique_ptr<LauncherBackend> createLauncherBackend()
{
    return std::make_unique<LinuxLauncherBackend>();
}

} // namespace Platform
} // namespace Luch
