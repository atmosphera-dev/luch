#pragma once

#include <QString>

namespace Luch {

class Transport
{
public:
    virtual ~Transport() = default;

    // True if a running app accepted the target. False falls back to launch.
    virtual bool openInRunningInstance(const QString &desktopId,
                                       const QString &profile,
                                       const QString &program,
                                       const QString &url,
                                       const QString &token) = 0;
};

} // namespace Luch
