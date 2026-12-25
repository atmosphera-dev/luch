#pragma once

#include <QByteArray>
#include <QHash>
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

// The directories browser packages install their programs to. root stands in
// for "/" in tests.
QStringList packagedProgramDirectories(const QString &root = QString());

// Where a program must live for its file name to say what it is: directly in one
// of these directories. Anywhere else it may be somebody's own wrapper.
struct TrustedLayout {
    QStringList programDirectories = packagedProgramDirectories();
    QString systemConfig = QStringLiteral("/etc");
};

// How a request may reach a running browser. Anything not fully understood is
// Command: starting the original command line is always correct.
struct LaunchRoute {
    enum Kind { Command, Chromium, Mozilla, UriOnly };
    Kind kind = Command;
    QString chromiumDirectory;  // Chromium: the one user data directory
    QString mozillaApplication; // Mozilla: "firefox", ...
    QString mozillaBusName;     // Mozilla: the one profile's bus name
};

LaunchRoute routeRequest(const LaunchRequest &request,
                         const TrustedLayout &layout = {});

// The parts of routeRequest(). An empty string or nullopt means "not
// understood, use the command".
QString resolveProgram(const QString &program, const QString &searchPath);
bool isTrustedProgram(const QString &canonicalPath, const TrustedLayout &layout);
bool scriptChoosesProfile(const QString &program);
bool hasActiveContent(const QString &configFile);
bool chromiumFlagsConfigured(const QString &product, const QString &configHome,
                             const QString &systemConfig);
bool chromiumEnvironmentOverrides(const QProcessEnvironment &environment);
QString userConfigHome(const QProcessEnvironment &environment);
QString chromiumDataDirectory(const LaunchRequest &request,
                              const QString &defaultDirectory);
bool mozillaEnvironmentOverrides(const QProcessEnvironment &environment);
using IniSections = QHash<QString, QHash<QString, QString>>;
std::optional<IniSections> parseMozillaIni(const QByteArray &content);
QString mozillaNamedProfile(const QString &application, const QString &name,
                            const QProcessEnvironment &environment);
QString mozillaProfileDirectory(const QString &application,
                                const LaunchRequest &request);
QString mozillaBusName(const QString &application,
                       const QString &profileDirectory);

// The complete argv, program first, with the token as a Chromium switch.
QStringList chromiumArguments(const LaunchRequest &request,
                              const QString &token);

} // namespace Luch
