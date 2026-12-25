#include "launcherbackend.h"
#include "launchrequest.h"
#include "platform.h"

#include <LayerShellQt/Shell>
#include <QStandardPaths>

namespace Luch {

namespace {

constexpr auto shellIntegration = "QT_WAYLAND_SHELL_INTEGRATION";
bool hadShellIntegration = false;
QString priorShellIntegration;

class LinuxLauncherBackend final : public LauncherBackend
{
public:
    QProcessEnvironment childEnvironment() const override
    {
        // LayerShellQt's useLayerShell() exports QT_WAYLAND_SHELL_INTEGRATION
        // into our own environment; launched Qt apps would inherit it and die.
        // Give children the pre-useLayerShell state, not blanket removal.
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QString name = QString::fromLatin1(shellIntegration);
        if (hadShellIntegration)
            env.insert(name, priorShellIntegration);
        else
            env.remove(name);
        return env;
    }

    void open(const LaunchRequest &request, const QString &token,
              Done done) override
    {
        LaunchRequest command = request;
        if (!token.isEmpty())
            command.environment.insert(QStringLiteral("XDG_ACTIVATION_TOKEN"),
                                       token);
        openCommand(command, done);
    }

    void persistClipboard(const QString &text) override
    {
        // Wayland selections die with their owner; wl-copy daemonizes and
        // keeps the selection alive after we exit. Best effort only.
        LaunchRequest command;
        command.program =
            QStandardPaths::findExecutable(QStringLiteral("wl-copy"));
        command.arguments = {text};
        command.environment = childEnvironment();
        if (!command.program.isEmpty())
            startDetached(command);
    }
};

} // namespace

namespace Platform {

void preAppInit()
{
    // Remembered for childEnvironment(), before useLayerShell() exports its own.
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
