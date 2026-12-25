#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include <optional>

#include "target.h"

namespace Luch {

// Everything the user meant at the moment they acted.
struct LaunchIntent {
    quint64 serial = 0;
    quint64 targetIdentity = 0;
    Target target;
    QString presentedUrl; // empty = the target's own form
    QString execLine;
    QString desktopId;
    bool dbusActivatable = false;
    QString workingDirectory;
    QProcessEnvironment environment;
};

// One launch, built once from the intent and const from then on. No later
// step reads picker state, the current directory or our environment.
struct LaunchRequest {
    quint64 serial = 0;
    quint64 targetIdentity = 0;
    QString selectedUrl;
    QString program;
    QStringList arguments;
    QString workingDirectory;
    QProcessEnvironment environment;
    QString desktopId;
    bool dbusActivatable = false;
};

QString selectedTargetUrl(const Target &target, const QString &presentedUrl);
QString expandFieldCodes(const QString &token, const Target &target,
                         const QString &selectedUrl);

// Empty when the Exec line names no program; errorMessage then says why.
std::optional<LaunchRequest> buildLaunchRequest(const LaunchIntent &intent,
                                                QString *errorMessage = nullptr);

} // namespace Luch
