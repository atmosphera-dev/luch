#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QSurfaceFormat>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSystemTrayIcon>
#include <QUrl>

#include <cstring>
#include <utility>

#include "augmentationpipeline.h"
#include "backdrop.h"
#include "browserregistry.h"
#include "config.h"
#include "focustoken.h"
#include "launcher.h"
#include "launcherbackend.h"
#include "openrequests.h"
#include "pickerwindow.h"
#include "platform.h"
#include "queue.h"
#include "settings.h"
#include "settingsaction.h"
#include "singleinstance.h"
#include "target.h"
#include "transport.h"
#include "urltools.h"

namespace {

void logPayload(const QVariantMap &payload)
{
    qInfo().noquote()
        << "luch payload:"
        << QString::fromUtf8(
               QJsonDocument(QJsonObject::fromVariantMap(payload))
                   .toJson(QJsonDocument::Compact));
}

void relayOpenRequests(Luch::OpenRequests &requests, QObject &context)
{
    QObject::connect(&requests, &Luch::OpenRequests::targetArrived, &context,
                     [](const QString &target) {
                         const auto start = [](const QString &exe, const QStringList &args) {
                             return QProcess::startDetached(exe, args);
                         };
                         if (!Luch::relayOpenRequest(QCoreApplication::applicationFilePath(),
                                                     target, start))
                             qWarning("luch: could not start the picker for an open request");
                     });
    requests.beginDelivery();
}

// `luch --daemon`: the minimal resident settings daemon — its whole
// job is settings + tray; pickers stay short-lived and read settings
// at startup.
int runDaemon(int argc, char *argv[])
{
    // QApplication (not QGuiApplication): QSystemTrayIcon + QMenu are
    // QWidget-based.
    QApplication app(argc, argv);
    auto requests = Luch::Platform::createOpenRequests(app);
    QCoreApplication::setApplicationName(QStringLiteral("Luch"));
    QCoreApplication::setOrganizationName(QStringLiteral("luch"));

    Luch::Settings settings;
    settings.save(); // daemon-owned: materialize (incl. one-time migration)
    relayOpenRequests(*requests, settings);

    QSystemTrayIcon tray(Luch::Platform::trayIcon());
    tray.setToolTip(QStringLiteral("luch — link router settings"));

    QMenu menu;
    QAction *const dissectionAction =
        menu.addAction(QObject::tr("Always show bottom panel"));
    Luch::bindSettingAction(*dissectionAction, settings,
                            &Luch::Settings::showDissection,
                            &Luch::Settings::setShowDissection,
                            &Luch::Settings::showDissectionChanged);

    QAction *const logAction = menu.addAction(QObject::tr("Log payload"));
    Luch::bindSettingAction(*logAction, settings,
                            &Luch::Settings::logPayload,
                            &Luch::Settings::setLogPayload,
                            &Luch::Settings::logPayloadChanged);

    menu.addSeparator();
    QAction *const quitAction = menu.addAction(QObject::tr("Quit"));
    QObject::connect(quitAction, &QAction::triggered, &app,
                     &QCoreApplication::quit);

    tray.setContextMenu(&menu);
    tray.show();
    return app.exec();
}

// `luch --settings`: the settings UI directly — the escape hatch for
// watcher-less environments (stock GNOME, test VMs).
int runSettings(QGuiApplication &app, Luch::OpenRequests &requests)
{
    Luch::Settings settings;
    relayOpenRequests(requests, settings);

    QQmlApplicationEngine engine;
    engine.setInitialProperties({
        {QStringLiteral("preferences"), QVariant::fromValue(&settings)},
    });
    engine.load(QUrl(QStringLiteral("qrc:/Luch/ui/SettingsWindow.qml")));
    if (engine.rootObjects().isEmpty()) {
        qCritical() << "luch: settings UI failed to load";
        return 1;
    }
    return app.exec();
}

int runSettings(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    auto requests = Luch::Platform::createOpenRequests(app);
    QCoreApplication::setApplicationName(QStringLiteral("Luch"));
    QCoreApplication::setOrganizationName(QStringLiteral("luch"));
    return runSettings(app, *requests);
}

// `luch --inspect <url>`: QtCore-only early-out (like --set-default) —
// parse the target, run the augmentation pipeline, print
// {"roster":[…],"payload":{…}} as indented JSON. No Wayland, no QML.
int inspectTarget(int argc, char *argv[], const QString &argument)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Luch"));
    QCoreApplication::setOrganizationName(QStringLiteral("luch"));

    Luch::Target target;
    QString parseError;
    if (!Luch::Target::parse(argument, target, &parseError)) {
        qCritical().noquote() << parseError;
        return 2;
    }

    Luch::Settings settings;
    Luch::AugmentationPipeline pipeline;
    pipeline.setPluginConfigs(settings.pluginConfigs());
    pipeline.setMaxHops(settings.maxHops());
    pipeline.discoverAndLoad();
    const QVariantMap payload = pipeline.run(target.toMap());
    if (settings.logPayload())
        logPayload(payload);

    const QJsonObject root{
        {QStringLiteral("roster"),
         QJsonArray::fromVariantList(pipeline.roster())},
        {QStringLiteral("payload"), QJsonObject::fromVariantMap(payload)},
    };
    printf("%s\n",
           QJsonDocument(root).toJson(QJsonDocument::Indented).constData());
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--set-default") == 0) {
            QCoreApplication app(argc, argv);
            return Luch::Platform::setDefaultHandler();
        }
        if (qstrcmp(argv[i], "--daemon") == 0)
            return runDaemon(argc, argv);
        if (qstrcmp(argv[i], "--settings") == 0)
            return runSettings(argc, argv);
        if (qstrcmp(argv[i], "--inspect") == 0) {
            if (i + 1 >= argc) {
                qCritical().noquote()
                    << QStringLiteral("luch: --inspect needs a target");
                return 2;
            }
            return inspectTarget(argc, argv,
                                 QString::fromLocal8Bit(argv[i + 1]));
        }
    }

    // A version probe does not need a screen.
    if (argc == 2 && (qstrcmp(argv[1], "--version") == 0
                      || qstrcmp(argv[1], "-v") == 0)) {
        printf("Luch %s\n", LUCH_VERSION);
        return 0;
    }

    Luch::Platform::preAppInit();

    QGuiApplication app(argc, argv);
    auto requests = Luch::Platform::createOpenRequests(app);
    QCoreApplication::setApplicationName(QStringLiteral("Luch"));
    QCoreApplication::setApplicationVersion(QStringLiteral(LUCH_VERSION));
    QCoreApplication::setOrganizationName(QStringLiteral("luch"));

    // Multisample the picker's surface: vertex AA does not reach the
    // rounded-rectangle path, so arcs render stepped without it. 4x
    // MSAA costs nothing at this window size and makes corners/borders
    // read like modern UI. Falls back gracefully where unsupported.
    {
        QSurfaceFormat format;
        format.setSamples(4);
        QSurfaceFormat::setDefaultFormat(format);
    }

    // Bundled typography (OFL): Inter for UI/labels, JetBrains Mono for
    // URL/anatomy data. Luch Labels covers the lamp labels and ordinals.
    for (const char *font : {"Inter-Regular.ttf", "Inter-Medium.ttf",
                             "Inter-SemiBold.ttf",
                             "JetBrainsMono-Regular.ttf",
                             "JetBrainsMono-Medium.ttf", "Luch.ttf"}) {
        if (QFontDatabase::addApplicationFont(
                QStringLiteral(":/Luch/assets/fonts/%1").arg(font)) == -1)
            qWarning() << "luch: bundled font failed to load:" << font;
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Luch — link router: pick which browser opens a URL "
                       "or local HTML file."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption setDefaultOption(
        QStringLiteral("set-default"), Luch::Platform::defaultHandlerHelp());
    parser.addOption(setDefaultOption);
    parser.addPositionalArgument(
        QStringLiteral("target"),
        QStringLiteral("URL or local HTML file to route to a browser."));
    parser.process(app);

    const QStringList args = parser.positionalArguments();
    QString raw;
    if (args.isEmpty()) {
        switch (requests->launchReason()) {
        case Luch::LaunchReason::Shell:
            parser.showHelp(2);
        case Luch::LaunchReason::Finder:
            return runSettings(app, *requests);
        case Luch::LaunchReason::OpenRequest:
            raw = requests->waitForFirst();
            if (raw.isEmpty())
                return 2;
            break;
        }
    } else {
        raw = args.first();
    }

    Luch::SingleInstance single;
    QObject::connect(&single, &Luch::SingleInstance::targetArrived,
                     requests.get(), &Luch::OpenRequests::submit);
    Luch::Target target;
    int exitWithoutPicker = 2;
    bool fromArgv = !args.isEmpty();
    for (;;) {
        QString parseError;
        if (Luch::Target::parse(raw, target, &parseError)) {
            if (single.tryClaim(target))
                break;
            exitWithoutPicker = 0;
        } else {
            if (fromArgv) {
                qCritical().noquote() << parseError;
                return 2;
            }
            qWarning().noquote() << parseError;
        }
        if (!requests->hasPending())
            return exitWithoutPicker;
        raw = requests->takeNext();
        fromArgv = false;
    }

    Luch::Config config;
    // Pickers read the unified settings at startup (daemon-owned;
    // they never write).
    Luch::Settings settings;
    Luch::AugmentationPipeline pipeline;
    pipeline.setPluginConfigs(settings.pluginConfigs());
    pipeline.setMaxHops(settings.maxHops());
    pipeline.discoverAndLoad();

    Luch::TargetQueue queue;
    const auto enqueue = [&queue, &pipeline, &settings](Luch::Target t) {
        const auto identity = queue.reserveIdentity();
        t.pluginData = pipeline.run(t.toMap(), identity);
        if (settings.logPayload())
            logPayload(t.pluginData);
        queue.append(identity, t, pipeline.processingStage(identity));
    };
    QObject::connect(&pipeline, &Luch::AugmentationPipeline::payloadUpdated,
                     &queue, &Luch::TargetQueue::updatePayload);
    QObject::connect(&queue, &Luch::TargetQueue::targetRemoved,
                     &pipeline, &Luch::AugmentationPipeline::discardTarget);
    enqueue(target);

    const QStringList mimeMatches =
        target.kind == Luch::Target::HtmlFile
            ? QStringList{QStringLiteral("text/html"),
                          QStringLiteral("application/xhtml+xml")}
            : QStringList{QStringLiteral("x-scheme-handler/http")};

    Luch::BrowserRegistry registry(&config, mimeMatches);
    auto launcherBackend = Luch::Platform::createLauncherBackend();
    Luch::Launcher launcher(*launcherBackend);
    launcher.setTarget(target);

    // Native and socket targets share the buffer and augmentation path.
    // Keep delivery paused until both the queue and picker are wired up.
    QObject::connect(requests.get(), &Luch::OpenRequests::targetArrived, &queue,
                     [enqueue](const QString &raw) {
                         Luch::Target t;
                         QString err;
                         if (Luch::Target::parse(raw, t, &err))
                             enqueue(t);
                         else
                             qWarning().noquote() << err;
                     });

    QQmlApplicationEngine engine;
    Luch::Platform::installImageProviders(engine);
    engine.rootContext()->setContextProperty(QStringLiteral("queue"),
                                             &queue);
    engine.rootContext()->setContextProperty(QStringLiteral("browserRegistry"),
                                             &registry);
    engine.rootContext()->setContextProperty(QStringLiteral("launcher"),
                                             &launcher);
    engine.rootContext()->setContextProperty(QStringLiteral("pluginRoster"),
                                             pipeline.roster());
    Luch::UrlTools urlTools;
    engine.rootContext()->setContextProperty(QStringLiteral("urlTools"),
                                             &urlTools);
    engine.rootContext()->setContextProperty(QStringLiteral("settings"),
                                             &settings);
    auto backgroundEffect = Luch::Platform::createBackdrop();
    engine.rootContext()->setContextProperty(QStringLiteral("backgroundEffect"),
                                              backgroundEffect.get());
    // Qt Quick's distance-field renderer defaults to LCD coverage on
    // desktop GL. That coverage assumes an opaque backdrop. The first
    // QQuickWindow constructs the scene-graph context and reads this option;
    // restore the caller's environment before any external app can launch.
    constexpr auto textAntialiasing = "QSG_DISTANCEFIELD_ANTIALIASING";
    const QByteArray previousTextAntialiasing = qgetenv(textAntialiasing);
    qputenv(textAntialiasing, "gray");
    engine.load(QUrl(QStringLiteral("qrc:/Luch/ui/Main.qml")));
    if (previousTextAntialiasing.isNull())
        qunsetenv(textAntialiasing);
    else
        qputenv(textAntialiasing, previousTextAntialiasing);
    if (engine.rootObjects().isEmpty()) {
        qCritical() << "luch: QML root failed to load";
        return 1;
    }

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) {
        qCritical() << "luch: QML root is not a Window";
        return 1;
    }

    auto activationRequester = Luch::Platform::createFocusTokenRequester();
    auto transport = Luch::Platform::createTransport();
    if (config.focusFollowOnOpen())
        launcher.setActivationSource(activationRequester.get(), window);
    launcher.setTransport(transport.get());

    // Submit the desired region at scene-graph synchronization, once
    // protocol and surface readiness have both been established.
    backgroundEffect->setWindow(window);

    // Queue cursor → per-item target/launcher/registry repopulation.
    QObject::connect(&queue, &Luch::TargetQueue::currentChanged, &app,
                     [&queue, &launcher, &registry] {
                         const Luch::Target *t = queue.current();
                         if (!t)
                             return;
                         launcher.setTarget(*t);
                         registry.setMimeMatches(
                             t->kind == Luch::Target::HtmlFile
                                 ? QStringList{QStringLiteral("text/html"),
                                               QStringLiteral(
                                                   "application/xhtml+xml")}
                                 : QStringList{QStringLiteral(
                                     "x-scheme-handler/http")});
                     });

    bool done = false;
    bool handledAny = false;
    Luch::PickerWindow picker(window);
    const bool restorePickerAfterLaunch =
        Luch::Platform::browserLaunchDeactivatesPicker();
    if (restorePickerAfterLaunch) {
        picker.setKeepOpenOnDeactivate([&launcher, &queue] {
            return launcher.launchPending() || queue.count() > 1;
        });
    }
    QObject::connect(&picker, &Luch::PickerWindow::dismissed, &app,
                     [&app, &done, &handledAny](int) {
                         if (done)
                             return;
                         done = true;
                         app.exit(handledAny ? 0 : 1);
                     });
    quint64 launchingTarget = 0;
    QObject::connect(&launcher, &Luch::Launcher::applicationLaunchStarted, &app,
                     [&] { launchingTarget = queue.currentId(); });
    const auto reactivatePicker = [&] {
        if (restorePickerAfterLaunch && !done && queue.count() > 0)
            Luch::Platform::showPickerWindow(window);
    };
    QObject::connect(&launcher, &Luch::Launcher::launched, &app,
                     [&] {
                         handledAny = true;
                         if (launchingTarget)
                             queue.remove(std::exchange(launchingTarget, 0));
                         else
                             queue.removeCurrent();
                         reactivatePicker();
                     });
    QObject::connect(&launcher, &Luch::Launcher::launchFailed, &app,
                     [&] {
                         if (std::exchange(launchingTarget, 0))
                             reactivatePicker();
                     });
    QObject::connect(&launcher, &Luch::Launcher::copied, &app,
                     [&queue, &handledAny] {
                         handledAny = true;
                         queue.removeCurrent();
                     });
    QObject::connect(&queue, &Luch::TargetQueue::countChanged, &app,
                     [&app, &done, &handledAny, &queue] {
                         if (done)
                             return;
                         if (queue.count() > 0)
                             return;
                         done = true;
                         app.exit(handledAny ? 0 : 1);
                     });
    requests->beginDelivery();
    Luch::Platform::showPickerWindow(window);

    return app.exec();
}
