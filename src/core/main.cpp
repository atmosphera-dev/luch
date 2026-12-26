#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QSurfaceFormat>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QUrl>

#include <cstdio>
#include <cstring>
#include <memory>

#include "augmentationpipeline.h"
#include "backdrop.h"
#include "browserregistry.h"
#include "config.h"
#include "focustoken.h"
#include "launcher.h"
#include "launcherbackend.h"
#include "openrequests.h"
#include "pickerprocess.h"
#include "pickersession.h"
#include "pickerwindow.h"
#include "platform.h"
#include "queue.h"
#include "settings.h"
#include "settingswindow.h"
#include "singleinstance.h"
#include "startmode.h"
#include "target.h"
#include "transport.h"
#include "tray.h"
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
    Luch::relayOpenRequests(requests, context, QCoreApplication::applicationFilePath(),
                            Luch::startPicker);
    requests.beginDelivery();
}

// `luch --daemon`: the minimal resident settings daemon. Its whole job is
// settings + tray; pickers stay short-lived.
int runDaemon(int argc, char *argv[])
{
    // QApplication (not QGuiApplication): QSystemTrayIcon + QMenu are
    // QWidget-based.
    QApplication app(argc, argv);
    auto requests = Luch::Platform::createOpenRequests(app);
    QCoreApplication::setApplicationName(QStringLiteral("Luch"));
    QCoreApplication::setOrganizationName(QStringLiteral("luch"));
    relayOpenRequests(*requests, app);
    return Luch::runTray(*requests, Luch::TrayStart::Daemon);
}

// `luch --settings`: the settings UI directly — the escape hatch for
// watcher-less environments (stock GNOME, test VMs).
int runSettings(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    auto requests = Luch::Platform::createOpenRequests(app);
    QCoreApplication::setApplicationName(QStringLiteral("Luch"));
    QCoreApplication::setOrganizationName(QStringLiteral("luch"));

    Luch::Settings settings;
    relayOpenRequests(*requests, settings);

    Luch::SettingsWindow window(settings);
    if (!window.show())
        return 1;
    QObject::connect(requests.get(), &Luch::OpenRequests::openedAgain, &app,
                     [&window] { window.show(); });
    return app.exec();
}

// argc by reference: the application keeps using it.
std::unique_ptr<QGuiApplication> createApplication(int &argc, char *argv[])
{
    if (Luch::Platform::startMayBecomeTray())
        return std::make_unique<QApplication>(argc, argv);
    return std::make_unique<QGuiApplication>(argc, argv);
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
    const std::optional<QString> systemLink = Luch::Platform::systemLink();
    if (systemLink) {
        argc = 1; // neither we nor Qt may read options from a link
    } else {
        // Not for a link: closing the console would end the picker with it.
        Luch::Platform::attachConsole();
        Luch::Platform::leaveLinkOrder();
    }

    const auto unregister = Luch::Platform::unregisterAction();
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--set-default") == 0) {
            QCoreApplication app(argc, argv);
            return Luch::Platform::setDefaultHandler();
        }
        if (unregister && qstrcmp(argv[i], "--unregister") == 0) {
            QCoreApplication app(argc, argv);
            return unregister->run();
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

    const auto application = createApplication(argc, argv);
    QGuiApplication &app = *application;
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
    if (unregister)
        parser.addOption({QStringLiteral("unregister"), unregister->help});
    QCommandLineOption reportClaimOption(Luch::reportClaimOption());
    reportClaimOption.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(reportClaimOption);
    parser.addPositionalArgument(
        QStringLiteral("target"),
        QStringLiteral("URLs or local HTML files to route to a browser."),
        QStringLiteral("[target...]"));
    parser.process(app);

    const QStringList args =
        systemLink ? QStringList{*systemLink} : parser.positionalArguments();
    QString raw;
    if (args.isEmpty()) {
        switch (Luch::startMode(requests->launchReason())) {
        case Luch::StartMode::Help:
            parser.showHelp(2);
        case Luch::StartMode::Tray:
            relayOpenRequests(*requests, app);
            return Luch::runTray(*requests, Luch::TrayStart::AppOpened);
        case Luch::StartMode::Picker:
            raw = requests->waitForFirst();
            if (raw.isEmpty())
                return 2;
            break;
        }
    } else {
        raw = args.first();
        for (const QString &arg : args.sliced(1))
            requests->submit(arg);
    }

    Luch::SingleInstance single;
    QObject::connect(&single, &Luch::SingleInstance::targetArrived,
                     requests.get(), &Luch::OpenRequests::submit);
    Luch::Target target;
    int exitWithoutPicker = 2;
    const auto claimSettled = [&parser, &reportClaimOption] {
        Luch::Platform::leaveLinkOrder();
        if (parser.isSet(reportClaimOption))
            Luch::reportClaim();
    };
    if (systemLink)
        Luch::Platform::awaitEarlierLinks();
    for (;;) {
        QString parseError;
        if (Luch::Target::parse(raw, target, &parseError)) {
            if (single.tryClaim(target))
                break;
            exitWithoutPicker = 0;
        } else {
            qWarning().noquote() << parseError;
        }
        if (!requests->hasPending()) {
            claimSettled();
            return exitWithoutPicker;
        }
        raw = requests->takeNext();
    }
    claimSettled();

    Luch::Config config;
    Luch::Settings settings;
    Luch::AugmentationPipeline pipeline;
    const auto applySettings = [&pipeline, &settings] {
        pipeline.setPluginConfigs(settings.pluginConfigs());
        pipeline.setMaxHops(settings.maxHops());
    };
    applySettings();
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
    Luch::Launcher launcher(*launcherBackend,
                            Luch::Platform::createTransport());
    launcher.setTarget(target, queue.currentId());

    // Forwarded targets and links from the system share this path: they enter
    // the queue after the augmentation pipeline. Refused ones are logged and
    // dropped; they must not kill the owner. The settings may have changed
    // since we started, for example to turn a plugin off. Delivery stays
    // paused until both the queue and picker are wired up.
    QObject::connect(requests.get(), &Luch::OpenRequests::targetArrived, &queue,
                     [enqueue, applySettings, &settings](const QString &raw) {
                         Luch::Target t;
                         QString err;
                         if (!Luch::Target::parse(raw, t, &err)) {
                             qWarning().noquote() << err;
                             return;
                         }
                         settings.reload();
                         applySettings();
                         enqueue(t);
                     });

    Luch::UrlTools urlTools;
    const auto backgroundEffect = Luch::Platform::createBackdrop();

    // After every object that the QML reads: the engine and its window have to
    // go first, or their bindings see null at the end.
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
    engine.rootContext()->setContextProperty(QStringLiteral("urlTools"),
                                             &urlTools);
    engine.rootContext()->setContextProperty(QStringLiteral("settings"),
                                             &settings);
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
    if (config.focusFollowOnOpen())
        launcher.setActivationSource(activationRequester.get(), window);

    // Submit the desired region at scene-graph synchronization, once
    // protocol and surface readiness have both been established.
    backgroundEffect->setWindow(window);

    // Queue cursor → per-item target/launcher/registry repopulation.
    QObject::connect(&queue, &Luch::TargetQueue::currentChanged, &app,
                     [&queue, &launcher, &registry] {
                         const Luch::Target *t = queue.current();
                         if (!t) {
                             launcher.clearTarget();
                             return;
                         }
                         launcher.setTarget(*t, queue.currentId());
                         registry.setMimeMatches(
                             t->kind == Luch::Target::HtmlFile
                                 ? QStringList{QStringLiteral("text/html"),
                                               QStringLiteral(
                                                   "application/xhtml+xml")}
                                 : QStringList{QStringLiteral(
                                     "x-scheme-handler/http")});
                     });

    Luch::PickerWindow picker(window);
    Luch::PickerSession session(&queue, &launcher);
    QObject::connect(&session, &Luch::PickerSession::showRequested, &picker,
                     &Luch::PickerWindow::show);
    QObject::connect(&session, &Luch::PickerSession::hideRequested, &picker,
                     &Luch::PickerWindow::hide);
    QObject::connect(&picker, &Luch::PickerWindow::dismissed, &session,
                     &Luch::PickerSession::dismiss);
    // Before the exit: a link that still arrives would be lost here.
    QObject::connect(&session, &Luch::PickerSession::finished, &single,
                     &Luch::SingleInstance::leave);
    QObject::connect(&session, &Luch::PickerSession::finished, &app,
                     &QCoreApplication::exit);
    if (Luch::Platform::browserLaunchDeactivatesPicker()) {
        picker.setFocusLossAnswer([&session] { return session.focusLossAnswer(); });
        QObject::connect(&session, &Luch::PickerSession::restoreRequested,
                         &picker, &Luch::PickerWindow::restore);
        QObject::connect(&session, &Luch::PickerSession::focusWanted,
                         &picker, &Luch::PickerWindow::takeFocus);
    }
    // Accepted launches outlive the picker window; PickerSession ends us.
    app.setQuitOnLastWindowClosed(false);
    requests->beginDelivery();
    session.start();

    return app.exec();
}
