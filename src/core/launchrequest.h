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
    bool application = false; // execLine is an application, not a command
    bool activate = false;    // the browser may take the focus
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
    bool application = false;
    bool activate = false;
};

QString selectedTargetUrl(const Target &target, const QString &presentedUrl);
QString expandFieldCodes(const QString &token, const Target &target,
                         const QString &selectedUrl);

// Empty when the Exec line names no program; errorMessage then says why. An
// application's path is taken as it is and gets the selected URL, nothing else.
std::optional<LaunchRequest> buildLaunchRequest(const LaunchIntent &intent,
                                                QString *errorMessage = nullptr);

} // namespace Luch
