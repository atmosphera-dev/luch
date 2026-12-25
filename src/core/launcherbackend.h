#pragma once

#include <QStringList>
#include <functional>

namespace Luch {

struct LaunchCommand {
    QString program;
    QStringList arguments;
    QString activationToken;
    bool activate = false;
};

class LauncherBackend
{
public:
    using Done = std::function<void(bool ok, QString error)>;

    virtual ~LauncherBackend() = default;
    virtual bool isApplication(const QString &exec) const
    {
        Q_UNUSED(exec);
        return false;
    }

    // Complete exactly once on the GUI thread, either now or asynchronously.
    virtual void open(const LaunchCommand &command, Done done) = 0;
    virtual void persistClipboard(const QString &text) = 0;
};

} // namespace Luch
