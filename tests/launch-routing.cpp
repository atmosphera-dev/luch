#include "launchrequest.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <optional>

using namespace Luch;

namespace {
const QString url = QStringLiteral("https://selected.example/a%2Fb?x=1");
}

// Every case runs against a scratch root: <root>/usr, /opt, /etc and /home
// stand in for the real ones.
class LaunchRoutingTest : public QObject
{
    Q_OBJECT

    std::optional<QTemporaryDir> m_dir;
    QString m_root;
    TrustedLayout m_layout;

    QString path(const QString &relative) const { return m_root + '/' + relative; }

    void write(const QString &relative, const QByteArray &content = {})
    {
        QVERIFY(QDir().mkpath(QFileInfo(path(relative)).path()));
        QFile file(path(relative));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }

    void program(const QString &relative)
    {
        write(relative);
        QVERIFY(QFile::setPermissions(path(relative), QFile::ReadOwner | QFile::ExeOwner));
    }

    void link(const QString &target, const QString &relative)
    {
        QVERIFY(QDir().mkpath(QFileInfo(path(relative)).path()));
        QVERIFY(QFile::link(path(target), path(relative)));
    }

    // "%r" in the command stands for the scratch root.
    LaunchRequest request(QString exec) const
    {
        LaunchIntent intent;
        intent.presentedUrl = url;
        intent.execLine = exec.replace(QStringLiteral("%r"), m_root);
        intent.desktopId = QStringLiteral("org.example.Browser");
        intent.workingDirectory = QStringLiteral("/intent");
        intent.environment.insert(QStringLiteral("HOME"), path("home"));
        intent.environment.insert(QStringLiteral("PATH"),
                                  path("home/bin") + ':' + path("usr/local/bin") + ':'
                                      + path("usr/bin"));
        return *buildLaunchRequest(intent);
    }

    LaunchRoute route(const LaunchRequest &request) const
    {
        return routeRequest(request, m_layout);
    }

private Q_SLOTS:
    void init()
    {
        m_dir.emplace();
        QVERIFY(m_dir->isValid());
        m_root = QDir(m_dir->path()).canonicalPath();
        m_layout.programRoots = {path("usr"), path("opt")};
        m_layout.excludedRoots = {path("usr/local")};
        m_layout.systemConfig = path("etc");
        for (const char *name : {"chromium", "chromium-browser", "google-chrome-stable",
                                 "google-chrome-beta", "google-chrome-unstable", "brave",
                                 "firefox", "librewolf", "thunderbird", "epiphany", "env"})
            program(QStringLiteral("usr/bin/") + QLatin1String(name));
        QVERIFY(QDir().mkpath(path("home")));
    }

    void cleanup() { m_dir.reset(); }

    void chromiumProgramsUseOnlyTheirOwnDirectory_data()
    {
        QTest::addColumn<QString>("exec");
        QTest::addColumn<QString>("directory"); // empty = the command
        QTest::newRow("chromium") << "chromium %u" << "chromium";
        QTest::newRow("absolute") << "%r/usr/bin/chromium %u" << "chromium";
        QTest::newRow("chromium-browser") << "chromium-browser %u" << "chromium";
        QTest::newRow("stable") << "google-chrome-stable %u" << "google-chrome";
        QTest::newRow("beta") << "google-chrome-beta %u" << "google-chrome-beta";
        QTest::newRow("unstable") << "google-chrome-unstable %u" << "google-chrome-unstable";
        QTest::newRow("brave") << "brave %u" << "BraveSoftware/Brave-Browser";
        QTest::newRow("not installed") << "google-chrome %u" << "";
        QTest::newRow("similar name") << "chromium-dev %u" << "";
        QTest::newRow("env") << "env chromium %u" << "";
        QTest::newRow("env variable") << "env A=b chromium %u" << "";
        QTest::newRow("shell") << "sh -c \"chromium %u\"" << "";
        QTest::newRow("flatpak") << "flatpak run org.chromium.Chromium %u" << "";
        QTest::newRow("snap") << "snap run chromium %u" << "";
        QTest::newRow("relative path") << "./chromium %u" << "";
    }

    void chromiumProgramsUseOnlyTheirOwnDirectory()
    {
        QFETCH(QString, exec);
        QFETCH(QString, directory);
        const LaunchRoute result = route(request(exec));
        QCOMPARE(result.kind, directory.isEmpty() ? LaunchRoute::Command
                                                  : LaunchRoute::Chromium);
        QCOMPARE(result.chromiumDirectory,
                 directory.isEmpty() ? QString() : path("home/.config/" + directory));
    }

    void programMustBeWhatItsNameSays()
    {
        // A package may link its command into /opt.
        program("opt/google/chrome/google-chrome");
        link("opt/google/chrome/google-chrome", "usr/bin/google-chrome");
        QCOMPARE(route(request("google-chrome %u")).kind, LaunchRoute::Chromium);

        // The same name earlier in PATH is somebody's own wrapper.
        program("usr/local/bin/brave");
        QCOMPARE(route(request("brave %u")).kind, LaunchRoute::Command);
        program("home/bin/chromium");
        QCOMPARE(route(request("chromium %u")).kind, LaunchRoute::Command);

        // A link to another browser.
        link("usr/bin/brave", "home/bin/google-chrome-beta");
        QCOMPARE(route(request("google-chrome-beta %u")).kind, LaunchRoute::Command);
        link("usr/bin/librewolf", "home/bin/firefox");
        QVERIFY(QDir().mkpath(path("profile")));
        QCOMPARE(route(request("firefox --profile %r/profile %u")).kind,
                 LaunchRoute::Command);
        QCOMPARE(route(request("librewolf --profile %r/profile %u")).kind,
                 LaunchRoute::Mozilla);
    }

    void relativeSearchPathIsNotResolved()
    {
        auto launch = request("chromium %u");
        const QString trusted = path("usr/bin");
        for (const QString &before : {QStringLiteral(":"), QStringLiteral("bin:"),
                                      QStringLiteral(".:")}) {
            launch.environment.insert(QStringLiteral("PATH"), before + trusted);
            QCOMPARE(route(launch).kind, LaunchRoute::Command);
        }
        launch.environment.remove(QStringLiteral("PATH"));
        QCOMPARE(route(launch).kind, LaunchRoute::Command);
    }

    void chromiumArgumentsMustAllBeKnown_data()
    {
        QTest::addColumn<QString>("arguments");
        QTest::addColumn<QString>("directory"); // empty = the command
        const QString standard = QStringLiteral("home/.config/chromium");
        QTest::newRow("private") << "--incognito %u" << standard;
        QTest::newRow("new window") << "%u --new-window" << standard;
        QTest::newRow("profile") << "--profile-directory=\"Profile 1\" %u" << standard;
        QTest::newRow("terminator") << "--incognito -- %u" << standard;
        QTest::newRow("data directory") << "--user-data-dir=%r/other %u" << "other";
        QTest::newRow("relative data directory") << "--user-data-dir=other %u" << "";
        QTest::newRow("two data directories")
            << "--user-data-dir=%r/a --user-data-dir=%r/b %u" << "";
        QTest::newRow("split data directory") << "--user-data-dir %r/other %u" << "";
        QTest::newRow("empty profile") << "--profile-directory= %u" << "";
        QTest::newRow("app") << "--app=%u" << "";
        QTest::newRow("unknown switch") << "--proxy-server=x %u" << "";
        QTest::newRow("switch after terminator") << "-- --incognito %u" << "";
        QTest::newRow("second operand") << "%u https://other.example/" << "";
        QTest::newRow("url twice") << "%u %u" << "";
        QTest::newRow("no url") << "--incognito" << "";
    }

    void chromiumArgumentsMustAllBeKnown()
    {
        QFETCH(QString, arguments);
        QFETCH(QString, directory);
        const LaunchRoute result = route(request("chromium " + arguments));
        QCOMPARE(result.kind, directory.isEmpty() ? LaunchRoute::Command
                                                  : LaunchRoute::Chromium);
        QCOMPARE(result.chromiumDirectory,
                 directory.isEmpty() ? QString() : path(directory));
    }

    void chromiumArgvIsComplete()
    {
        const auto launch = request("chromium --incognito -- %u");
        QCOMPARE(chromiumArguments(launch, {}),
                 (QStringList{"chromium", "--incognito", "--", url}));
        QCOMPARE(chromiumArguments(launch, QStringLiteral("token")),
                 (QStringList{"chromium", "--xdg-activation-token=token",
                              "--incognito", "--", url}));
    }

    void configuredFlagsUseTheCommand_data()
    {
        QTest::addColumn<QString>("exec");
        QTest::addColumn<QString>("file");
        QTest::addColumn<QByteArray>("content");
        QTest::addColumn<bool>("command");
        const QByteArray active("# comment\n\n  --ozone-platform=x11\n");
        const QByteArray inactive("# --ozone-platform=x11\n\n   \n  # more\n");
        QTest::newRow("system") << "chromium %u" << "etc/chromium-flags.conf" << active << true;
        QTest::newRow("user") << "chromium %u" << "home/.config/chromium-flags.conf" << active
                              << true;
        QTest::newRow("comments") << "chromium %u" << "etc/chromium-flags.conf" << inactive
                                  << false;
        QTest::newRow("empty") << "chromium %u" << "etc/chromium-flags.conf" << QByteArray()
                               << false;
        QTest::newRow("debian") << "chromium %u" << "etc/chromium.d/default-flags" << active
                                << true;
        QTest::newRow("debian readme") << "chromium %u" << "etc/chromium.d/README" << active
                                       << false;
        QTest::newRow("fedora") << "chromium-browser %u" << "etc/chromium/chromium.conf"
                                << active << true;
        QTest::newRow("chrome") << "google-chrome-stable %u"
                                << "home/.config/chrome-flags.conf" << active << true;
        QTest::newRow("brave") << "brave %u" << "home/.config/brave-flags.conf" << active
                               << true;
        QTest::newRow("another product") << "brave %u" << "etc/chromium-flags.conf" << active
                                         << false;
        QTest::newRow("chrome is not chromium") << "chromium %u"
                                                << "home/.config/chrome-flags.conf" << active
                                                << false;
    }

    void configuredFlagsUseTheCommand()
    {
        QFETCH(QString, exec);
        QFETCH(QString, file);
        QFETCH(QByteArray, content);
        QFETCH(bool, command);
        write(file, content);
        QCOMPARE(route(request(exec)).kind,
                 command ? LaunchRoute::Command : LaunchRoute::Chromium);
    }

    void chromiumEnvironment()
    {
        for (const char *key : {"CHROMIUM_FLAGS", "CHROMIUM_USER_FLAGS", "CHROME_USER_FLAGS",
                                "CHROME_USER_DATA_DIR", "CHROME_CONFIG_HOME"}) {
            auto launch = request("chromium %u");
            launch.environment.insert(QLatin1String(key), QStringLiteral("/x"));
            QCOMPARE(route(launch).kind, LaunchRoute::Command);
        }
        auto launch = request("chromium %u");
        launch.environment.insert(QStringLiteral("CHROME_DESKTOP"), QStringLiteral("x"));
        QCOMPARE(route(launch).kind, LaunchRoute::Chromium);
        launch.environment.insert(QStringLiteral("XDG_CONFIG_HOME"), path("xdg"));
        QCOMPARE(route(launch).chromiumDirectory, path("xdg/chromium"));
        launch.environment.insert(QStringLiteral("XDG_CONFIG_HOME"), QStringLiteral("xdg"));
        QCOMPARE(route(launch).kind, LaunchRoute::Command);
        launch.environment.remove(QStringLiteral("XDG_CONFIG_HOME"));
        launch.environment.remove(QStringLiteral("HOME"));
        QCOMPARE(route(launch).kind, LaunchRoute::Command);
    }

    void mozillaNeedsOneKnownProfile_data()
    {
        QTest::addColumn<QString>("arguments");
        QTest::addColumn<bool>("routed");
        QTest::newRow("directory") << "--profile %r/work %u" << true;
        QTest::newRow("name") << "-P Work %u" << true;
        QTest::newRow("private") << "-P Work --private-window %u" << true;
        QTest::newRow("one-dash private") << "-P Work -private-window %u" << true;
        QTest::newRow("new window") << "--new-window %u -P Work" << true;
        QTest::newRow("new tab") << "-P Work -new-tab %u" << true;
        QTest::newRow("default profile") << "%u" << false;
        QTest::newRow("relative directory") << "--profile work %u" << false;
        QTest::newRow("missing directory") << "--profile %r/missing %u" << false;
        QTest::newRow("unknown name") << "-P Other %u" << false;
        QTest::newRow("two entries of one name") << "-P Twice %u" << false;
        QTest::newRow("two selectors") << "-P Work --profile %r/work %u" << false;
        QTest::newRow("no value") << "%u -P" << false;
        QTest::newRow("new instance") << "-P Work --new-instance %u" << false;
        QTest::newRow("no remote") << "-P Work --no-remote %u" << false;
        QTest::newRow("unknown") << "-P Work --kiosk %u" << false;
        QTest::newRow("no url") << "-P Work" << false;
    }

    void mozillaNeedsOneKnownProfile()
    {
        QFETCH(QString, arguments);
        QFETCH(bool, routed);
        QVERIFY(QDir().mkpath(path("work")));
        write("home/.mozilla/firefox/profiles.ini",
              "[General]\nStartWithLastProfile=1\n"
              "[Install1]\nDefault=other\n"
              "[Profile0]\nName=Work\nIsRelative=0\nPath=" + path("work").toUtf8() + "\n"
              "[Profile1]\nName=Twice\nIsRelative=0\nPath=" + path("work").toUtf8() + "\n"
              "[Profile2]\nName=Twice\nIsRelative=0\nPath=" + path("work").toUtf8() + "\n");
        const LaunchRoute result = route(request("firefox " + arguments));
        QCOMPARE(result.kind, routed ? LaunchRoute::Mozilla : LaunchRoute::Command);
        QCOMPARE(result.mozillaApplication, routed ? QStringLiteral("firefox") : QString());
        QCOMPARE(result.mozillaBusName,
                 routed ? mozillaBusName("firefox", QDir(path("work")).canonicalPath())
                        : QString());
    }

    void namedProfilesFollowTheIniFile()
    {
        QProcessEnvironment environment;
        environment.insert(QStringLiteral("HOME"), path("home"));
        const QByteArray entry("[Profile0]\nName=Work\nIsRelative=1\nPath=abc.work\n");
        QCOMPARE(mozillaNamedProfile("firefox", "Work", environment), QString());
        write("home/.config/mozilla/firefox/profiles.ini", entry);
        QCOMPARE(mozillaNamedProfile("firefox", "Work", environment),
                 path("home/.config/mozilla/firefox/abc.work"));
        QCOMPARE(mozillaNamedProfile("firefox", "work", environment), QString());
        // Which file wins depends on the Firefox version.
        write("home/.mozilla/firefox/profiles.ini", entry);
        QCOMPARE(mozillaNamedProfile("firefox", "Work", environment), QString());

        write("home/.librewolf/profiles.ini", entry);
        QCOMPARE(mozillaNamedProfile("librewolf", "Work", environment),
                 path("home/.librewolf/abc.work"));
        write("home/.thunderbird/profiles.ini",
              "[Profile0]\nName=Work\nIsRelative=1\nPath=/absolute\n");
        QCOMPARE(mozillaNamedProfile("thunderbird", "Work", environment), QString());
    }

    void mozillaEnvironment()
    {
        QVERIFY(QDir().mkpath(path("work")));
        for (const char *key : {"MOZ_NO_REMOTE", "MOZ_NEW_INSTANCE", "MOZ_DBUS_APP_NAME",
                                "MOZ_LEGACY_HOME", "XRE_PROFILE_PATH"}) {
            auto launch = request("firefox --profile %r/work %u");
            QCOMPARE(route(launch).kind, LaunchRoute::Mozilla);
            launch.environment.insert(QLatin1String(key), QStringLiteral("1"));
            QCOMPARE(route(launch).kind, LaunchRoute::Command);
        }
    }

    void profileIsNamedByItsCanonicalPath()
    {
        // base64("/home/u/.mozilla/firefox/ab~c") is
        // L2hvbWUvdS8ubW96aWxsYS9maXJlZm94L2FifmM=
        QCOMPARE(mozillaBusName("firefox", "/home/u/.mozilla/firefox/ab~c"),
                 QStringLiteral("org.mozilla.firefox."
                                "L2hvbWUvdS8ubW96aWxsYS9maXJlZm94L2FifmM_"));
        QCOMPARE(mozillaBusName("firefox", {}), QString());
        QCOMPARE(mozillaBusName("firefox", '/' + QString(200, 'x')), QString());

        QVERIFY(QDir().mkpath(path("work")));
        link("work", "alias");
        QCOMPARE(mozillaProfileDirectory("firefox", request("firefox --profile %r/alias %u")),
                 QDir(path("work")).canonicalPath());
    }

    void uriOnlyNeedsTheDeclarationAndNothingElse()
    {
        auto launch = request("epiphany %u");
        QCOMPARE(route(launch).kind, LaunchRoute::Command);
        launch.dbusActivatable = true;
        QCOMPARE(route(launch).kind, LaunchRoute::UriOnly);
        launch.arguments.prepend(QStringLiteral("--private-instance"));
        QCOMPARE(route(launch).kind, LaunchRoute::Command);
        launch.arguments = {url, url};
        QCOMPARE(route(launch).kind, LaunchRoute::Command);
        launch.arguments = {url};
        launch.desktopId.clear();
        QCOMPARE(route(launch).kind, LaunchRoute::Command);

        // A browser with its own protocol never falls back to a bare URL.
        launch = request("firefox %u");
        launch.dbusActivatable = true;
        QCOMPARE(route(launch).kind, LaunchRoute::Command);
        launch = request("flatpak run org.example.Browser %u");
        launch.dbusActivatable = true;
        QCOMPARE(route(launch).kind, LaunchRoute::Command);
    }
};

QTEST_GUILESS_MAIN(LaunchRoutingTest)
#include "launch-routing.moc"
