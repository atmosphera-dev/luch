#include "launcherbackend.h"

#include "launchrequest.h"

#include <QProcess>

namespace Luch {

bool LauncherBackend::isApplication(const QString &exec) const
{
    Q_UNUSED(exec);
    return false;
}

QProcessEnvironment LauncherBackend::childEnvironment() const
{
    return QProcessEnvironment::systemEnvironment();
}

bool startDetached(const LaunchRequest &request)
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
    proc.setProcessEnvironment(request.environment);
    return proc.startDetached();
}

void openCommand(const LaunchRequest &request,
                 const LauncherBackend::Done &done)
{
    const bool started = startDetached(request);
    done(started, started ? QString()
                          : QStringLiteral("Failed to start %1")
                                .arg(request.program));
}

} // namespace Luch
