#include "launchrequest.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>

#include <algorithm>

namespace Luch {

namespace {

// The program name decides the data directory, so one browser can never be
// handed to another. flagsWord finds the distribution's <name>-flags.conf.
struct ChromiumProduct {
    const char *program;
    const char *directory;
    const char *flagsWord;
};

constexpr ChromiumProduct chromiumProducts[] = {
    {"chromium", "chromium", "chromium"},
    {"chromium-browser", "chromium", "chromium"},
    {"google-chrome", "google-chrome", "chrome"},
    {"google-chrome-stable", "google-chrome", "chrome"},
    {"google-chrome-beta", "google-chrome-beta", "chrome"},
    {"google-chrome-unstable", "google-chrome-unstable", "chrome"},
    {"brave", "BraveSoftware/Brave-Browser", "brave"},
    {"brave-browser", "BraveSoftware/Brave-Browser", "brave"},
    {"brave-browser-stable", "BraveSoftware/Brave-Browser", "brave"},
};

const ChromiumProduct *chromiumProduct(const QString &name)
{
    for (const ChromiumProduct &product : chromiumProducts) {
        if (name == QLatin1String(product.program))
            return &product;
    }
    return nullptr;
}

bool isMozillaApplication(const QString &name)
{
    return name == QLatin1String("firefox")
        || name == QLatin1String("librewolf")
        || name == QLatin1String("thunderbird");
}

bool isUnder(const QString &path, const QString &root)
{
    return path.startsWith(root + QLatin1Char('/'));
}

} // namespace

QString selectedTargetUrl(const Target &target, const QString &presentedUrl)
{
    if (!presentedUrl.isEmpty())
        return presentedUrl;
    return target.kind == Target::HtmlFile && !target.urlForm.isEmpty()
               ? target.urlForm
               : target.raw;
}

QString expandFieldCodes(const QString &token, const Target &target,
                         const QString &selectedUrl)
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
            out += selectedUrl;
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
    return out;
}

std::optional<LaunchRequest> buildLaunchRequest(const LaunchIntent &intent,
                                                QString *errorMessage)
{
    const auto fail = [errorMessage](const QString &message) {
        if (errorMessage)
            *errorMessage = message;
        return std::nullopt;
    };

    const QStringList tokens = QProcess::splitCommand(intent.execLine);
    if (tokens.isEmpty())
        return fail(QStringLiteral("Empty Exec line"));

    LaunchRequest request;
    request.selectedUrl = selectedTargetUrl(intent.target, intent.presentedUrl);
    for (const QString &token : tokens) {
        const QString argument =
            expandFieldCodes(token, intent.target, request.selectedUrl);
        if (!argument.isEmpty())
            request.arguments.append(argument);
    }
    if (request.arguments.isEmpty())
        return fail(QStringLiteral("Exec line has no program"));

    request.program = request.arguments.takeFirst();
    request.serial = intent.serial;
    request.targetIdentity = intent.targetIdentity;
    request.workingDirectory = intent.workingDirectory;
    request.environment = intent.environment;
    request.desktopId = intent.desktopId;
    request.dbusActivatable = intent.dbusActivatable;
    return request;
}

QString resolveProgram(const QString &program, const QString &searchPath)
{
    if (QDir::isAbsolutePath(program))
        return QFileInfo(program).canonicalFilePath();
    if (program.contains(QLatin1Char('/')))
        return {};
    for (const QString &directory : searchPath.split(QLatin1Char(':'))) {
        // Empty and relative entries mean the current directory.
        if (!QDir::isAbsolutePath(directory))
            return {};
        const QFileInfo candidate(directory + QLatin1Char('/') + program);
        if (candidate.isFile() && candidate.isExecutable())
            return candidate.canonicalFilePath();
    }
    return {};
}

bool isTrustedProgram(const QString &canonicalPath, const TrustedLayout &layout)
{
    const auto containsProgram = [&canonicalPath](const QString &root) {
        return isUnder(canonicalPath, root);
    };
    return std::any_of(layout.programRoots.cbegin(), layout.programRoots.cend(),
                       containsProgram)
        && std::none_of(layout.excludedRoots.cbegin(),
                        layout.excludedRoots.cend(), containsProgram);
}

bool hasActiveContent(const QString &configFile)
{
    QFile file(configFile);
    if (!file.exists())
        return false;
    if (!file.open(QIODevice::ReadOnly))
        return true; // unknown content may matter
    while (!file.atEnd()) {
        const QByteArray line = file.readLine().trimmed();
        if (!line.isEmpty() && !line.startsWith('#'))
            return true;
    }
    return false;
}

// Launcher scripts add flags from these files, so our argv would not be the
// whole command.
bool chromiumFlagsConfigured(const QString &product, const QString &configHome,
                             const QString &systemConfig)
{
    const QStringList flagFiles{QStringLiteral("*%1*-flags.conf").arg(product)};
    QStringList files;
    for (const QString &directory : {systemConfig, configHome}) {
        const QDir dir(directory);
        for (const QString &name : dir.entryList(flagFiles, QDir::Files))
            files << dir.filePath(name);
    }
    if (product == QLatin1String("chromium")) {
        // Debian, Ubuntu and Fedora.
        const QDir snippets(systemConfig + QStringLiteral("/chromium.d"));
        for (const QString &name : snippets.entryList(QDir::Files)) {
            if (name != QLatin1String("README"))
                files << snippets.filePath(name);
        }
        files << systemConfig + QStringLiteral("/chromium-browser/default")
              << systemConfig + QStringLiteral("/chromium/chromium.conf");
    }
    return std::any_of(files.cbegin(), files.cend(), hasActiveContent);
}

bool chromiumEnvironmentOverrides(const QProcessEnvironment &environment)
{
    static const QRegularExpression overrides(QStringLiteral(
        "^(CHROME_USER_DATA_DIR|CHROME_CONFIG_HOME"
        "|(CHROMIUM|CHROME|GOOGLE_CHROME|BRAVE)_(\\w+_)?FLAGS)$"));
    const QStringList keys = environment.keys();
    return std::any_of(keys.cbegin(), keys.cend(), [](const QString &key) {
        return overrides.match(key).hasMatch();
    });
}

QString userConfigHome(const QProcessEnvironment &environment)
{
    const QString configHome =
        environment.value(QStringLiteral("XDG_CONFIG_HOME"));
    if (!configHome.isEmpty())
        return QDir::isAbsolutePath(configHome) ? configHome : QString();
    const QString home = environment.value(QStringLiteral("HOME"));
    return QDir::isAbsolutePath(home) ? home + QStringLiteral("/.config")
                                      : QString();
}

QString chromiumDataDirectory(const LaunchRequest &request,
                              const QString &defaultDirectory)
{
    const QString dataSwitch = QStringLiteral("--user-data-dir=");
    const QString profileSwitch = QStringLiteral("--profile-directory=");
    QString chosen;
    int urls = 0;
    bool switches = true; // until "--"
    for (const QString &argument : request.arguments) {
        if (argument == request.selectedUrl) {
            ++urls;
        } else if (!switches) {
            return {};
        } else if (argument == QLatin1String("--")) {
            switches = false;
        } else if (argument.startsWith(dataSwitch)) {
            const QString value = argument.mid(dataSwitch.size());
            if (!chosen.isEmpty() || !QDir::isAbsolutePath(value))
                return {};
            chosen = value;
        } else if (argument != QLatin1String("--incognito")
                   && argument != QLatin1String("--new-window")
                   && !(argument.startsWith(profileSwitch)
                        && argument.size() > profileSwitch.size())) {
            return {};
        }
    }
    if (urls != 1)
        return {};
    return chosen.isEmpty() ? defaultDirectory : chosen;
}

QStringList chromiumArguments(const LaunchRequest &request,
                              const QString &token)
{
    QStringList argv{request.program};
    // First, so that it stays a switch even when the command contains "--".
    if (!token.isEmpty())
        argv << QStringLiteral("--xdg-activation-token=%1").arg(token);
    return argv + request.arguments;
}

bool mozillaEnvironmentOverrides(const QProcessEnvironment &environment)
{
    // Each one changes whether a running instance is used, which one it is, or
    // where profile names are looked up.
    for (const char *key : {"MOZ_NO_REMOTE", "MOZ_NEW_INSTANCE",
                            "MOZ_DBUS_APP_NAME", "MOZ_LEGACY_HOME",
                            "XRE_PROFILE_PATH"}) {
        if (environment.contains(QLatin1String(key)))
            return true;
    }
    return false;
}

QString mozillaNamedProfile(const QString &application, const QString &name,
                            const QProcessEnvironment &environment)
{
    const QString home = environment.value(QStringLiteral("HOME"));
    const QString configHome = userConfigHome(environment);
    if (name.isEmpty() || !QDir::isAbsolutePath(home) || configHome.isEmpty())
        return {};
    QStringList roots;
    if (application == QLatin1String("firefox")) {
        roots << home + QStringLiteral("/.mozilla/firefox")
              << configHome + QStringLiteral("/mozilla/firefox")
              << home + QStringLiteral("/snap/firefox/common/.mozilla/firefox");
    } else {
        roots << home + QStringLiteral("/.") + application
              << configHome + QLatin1Char('/') + application
              << configHome + QLatin1Char('/') + application + QLatin1Char('/')
                     + application;
    }
    // Which one the browser reads depends on its version, so a second
    // profiles.ini makes the name ambiguous.
    roots.removeIf([](const QString &root) {
        return !QFileInfo::exists(root + QStringLiteral("/profiles.ini"));
    });
    if (roots.size() != 1)
        return {};

    const QDir root(roots.first());
    QSettings profiles(root.filePath(QStringLiteral("profiles.ini")),
                       QSettings::IniFormat);
    QStringList directories;
    for (const QString &group : profiles.childGroups()) {
        if (!group.startsWith(QLatin1String("Profile")))
            continue;
        profiles.beginGroup(group);
        if (profiles.value(QStringLiteral("Name")).toString() == name) {
            const QString path =
                profiles.value(QStringLiteral("Path")).toString();
            const bool relative =
                profiles.value(QStringLiteral("IsRelative")).toInt() == 1;
            const bool usable =
                !path.isEmpty() && relative != QDir::isAbsolutePath(path);
            directories << (!usable ? QString()
                            : relative ? root.filePath(path)
                                       : path);
        }
        profiles.endGroup();
    }
    return profiles.status() == QSettings::NoError && directories.size() == 1
        ? directories.first()
        : QString();
}

QString mozillaProfileDirectory(const QString &application,
                                const LaunchRequest &request)
{
    static const QStringList modes = {
        QStringLiteral("--private-window"), QStringLiteral("-private-window"),
        QStringLiteral("--new-window"),     QStringLiteral("-new-window"),
        QStringLiteral("--new-tab"),        QStringLiteral("-new-tab"),
    };
    QString directory;
    int selectors = 0;
    int urls = 0;
    for (int i = 0; i < request.arguments.size(); ++i) {
        const QString &argument = request.arguments.at(i);
        const QString next = request.arguments.value(i + 1);
        if (argument == request.selectedUrl) {
            ++urls;
        } else if (argument == QLatin1String("--profile")) {
            directory = QDir::isAbsolutePath(next) ? next : QString();
            ++selectors;
            ++i;
        } else if (argument == QLatin1String("-P")) {
            directory =
                mozillaNamedProfile(application, next, request.environment);
            ++selectors;
            ++i;
        } else if (!modes.contains(argument)) {
            return {};
        }
    }
    // Without a selector the browser picks its default profile, which only
    // the browser itself can tell.
    if (urls != 1 || selectors != 1 || directory.isEmpty())
        return {};
    const QFileInfo info(directory);
    return info.isDir() ? info.canonicalFilePath() : QString();
}

// nsDBusRemoteClient::GetRemoteDestinationName with the profile identified by
// its canonical path. Longer names are cut off there and could then belong to
// another profile, so they are not used.
QString mozillaBusName(const QString &application,
                       const QString &profileDirectory)
{
    if (profileDirectory.isEmpty())
        return {};
    static const QRegularExpression invalid(QStringLiteral("[^A-Za-z0-9_]"));
    QString profile = QString::fromLatin1(
        QFile::encodeName(profileDirectory).toBase64());
    profile.replace(invalid, QStringLiteral("_"));
    const QString name =
        QStringLiteral("org.mozilla.%1.%2").arg(application, profile);
    return name.size() <= 255 ? name : QString();
}

LaunchRoute routeRequest(const LaunchRequest &request,
                         const TrustedLayout &layout)
{
    LaunchRoute route;
    const QString name = QFileInfo(request.program).fileName();
    const ChromiumProduct *product = chromiumProduct(name);
    if (!product && !isMozillaApplication(name)) {
        if (request.dbusActivatable && !request.desktopId.isEmpty()
            && request.arguments == QStringList{request.selectedUrl})
            route.kind = LaunchRoute::UriOnly;
        return route;
    }

    const QString program = resolveProgram(
        request.program, request.environment.value(QStringLiteral("PATH")));
    if (!isTrustedProgram(program, layout))
        return route;
    // A link may lead to a different browser than its name says.
    const QString programName = QFileInfo(program).fileName();

    if (!product) {
        if (programName != name
            || mozillaEnvironmentOverrides(request.environment))
            return route;
        const QString busName =
            mozillaBusName(name, mozillaProfileDirectory(name, request));
        if (busName.isEmpty())
            return route;
        route.kind = LaunchRoute::Mozilla;
        route.mozillaApplication = name;
        route.mozillaBusName = busName;
        return route;
    }

    const ChromiumProduct *actual = chromiumProduct(programName);
    const QString configHome = userConfigHome(request.environment);
    if (!actual || qstrcmp(actual->directory, product->directory) != 0
        || configHome.isEmpty()
        || chromiumEnvironmentOverrides(request.environment)
        || chromiumFlagsConfigured(QLatin1String(product->flagsWord),
                                   configHome, layout.systemConfig))
        return route;
    const QString directory = chromiumDataDirectory(
        request,
        configHome + QLatin1Char('/') + QLatin1String(product->directory));
    if (directory.isEmpty())
        return route;
    route.kind = LaunchRoute::Chromium;
    route.chromiumDirectory = directory;
    return route;
}

} // namespace Luch
