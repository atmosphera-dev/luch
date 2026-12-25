#include "browserregistry.h"
#include "bundleiconprovider.h"
#include "focustoken.h"
#include "launcherbackend.h"
#include "pickerwindow.h"
#include "platform.h"
#include "test-config-home.h"

#include <QEventLoop>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSet>

namespace {

bool checkDiscovery(const QString &configHome)
{
    const QString safari = QStringLiteral("com.apple.Safari");
    for (const auto &mime : {QStringLiteral("x-scheme-handler/http"),
                             QStringLiteral("text/html")}) {
        QSet<QString> ids;
        bool foundSafari = false;
        for (const auto &browser : Luch::Platform::scanBrowsers({mime})) {
            if (browser.id == QStringLiteral("app.atmosphera.luch")
                || ids.contains(browser.id)
                || browser.name.endsWith(QStringLiteral(".app"), Qt::CaseInsensitive)) {
                qCritical() << "Unexpected browser entry" << browser.id << browser.name;
                return false;
            }
            ids.insert(browser.id);
            if (browser.id == safari) {
                const QFileInfo app(browser.exec);
                foundSafari = app.isAbsolute() && app.isDir()
                    && Luch::Platform::createLauncherBackend()->isApplication(browser.exec)
                    && browser.exec == browser.icon;
                qInfo().noquote() << mime << browser.name << browser.exec;
            }
        }
        if (!foundSafari) {
            qCritical() << "Launch Services did not find Safari for" << mime;
            return false;
        }
    }

    const QString prefs = QDir(configHome).filePath(QStringLiteral("luch"));
    if (!QDir().mkpath(prefs))
        return false;
    QFile file(QDir(prefs).filePath(QStringLiteral("config.json")));
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(R"({"browsers":[{"id":"com.apple.Safari","hidden":true}]})");
    file.close();
    const auto http = QStringLiteral("x-scheme-handler/http");
    Luch::Config config;
    Luch::BrowserRegistry registry(&config, {http});
    for (int row = 0; row < registry.rowCount(); ++row) {
        if (registry.idAt(row) == safari) {
            qCritical() << "Browser registry ignored the Safari hide entry";
            return false;
        }
    }
    return true;
}

bool checkIconPath(const QString &uiDir)
{
    QTemporaryDir fixture;
    const QString bundle = fixture.filePath(QStringLiteral("Browser # literal%25.app"));
    if (!fixture.isValid() || !QDir().mkpath(bundle))
        return false;
    const auto backend = Luch::Platform::createLauncherBackend();
    if (!backend->isApplication(bundle)
        || backend->isApplication(QFileInfo(bundle).fileName())
        || backend->isApplication(bundle + QStringLiteral(".app")))
        return false;

    QQmlEngine engine;
    Luch::Platform::installImageProviders(engine);
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQuick
        import "." as UI
        Image {
            required property string bundlePath
            source: resolver.path
            sourceSize: Qt.size(48, 48)
            UI.MacIconResolver { id: resolver; name: bundlePath }
        }
    )", QUrl::fromLocalFile(QDir(uiDir).filePath(QStringLiteral("test-icon.qml"))));
    const std::unique_ptr<QObject> image(component.createWithInitialProperties(
        {{QStringLiteral("bundlePath"), bundle}}));
    if (!image || image->property("status").toInt() != 1
        || image->property("sourceSize").toSize() != QSize(48, 48)) {
        qCritical() << "Could not load the escaped app icon" << bundle << component.errors();
        return false;
    }
    qInfo().noquote() << "Resolved icon through QML:" << bundle;
    return true;
}

bool checkFocusToken()
{
    auto requester = Luch::Platform::createFocusTokenRequester();
    bool answered = false;
    QObject::connect(requester.get(), &Luch::FocusTokenRequester::tokenReady,
                     [&answered](const QString &token) { answered = token.isEmpty(); });
    requester->requestToken(nullptr);
    if (answered)
        return false;
    QCoreApplication::processEvents(QEventLoop::AllEvents);
    return answered;
}

bool checkDeactivation()
{
    QQuickWindow window;
    Luch::PickerWindow picker(&window);
    if (window.type() != Qt::Window || !window.flags().testFlag(Qt::FramelessWindowHint)
        || !window.flags().testFlag(Qt::NoDropShadowWindowHint))
        return false;
    bool keepOpen = true;
    picker.setKeepOpenOnDeactivate([&keepOpen] { return keepOpen; });
    Luch::Platform::showPickerWindow(&window);

    QEvent activate(QEvent::WindowActivate);
    QEvent deactivate(QEvent::WindowDeactivate);
    QCoreApplication::sendEvent(&window, &activate);
    QCoreApplication::sendEvent(&window, &deactivate);
    if (!window.isVisible())
        return false;
    keepOpen = false;
    QCoreApplication::sendEvent(&window, &deactivate);
    return !window.isVisible();
}

// The browser can take focus before or after the open request completes.
bool checkFocusAfterLaunch(bool browserFocusedFirst)
{
    QQuickWindow window;
    Luch::PickerWindow picker(&window);
    bool launching = false;
    picker.setKeepOpenOnDeactivate([&launching] { return launching; });
    Luch::Platform::showPickerWindow(&window);
    const auto send = [&window](QEvent::Type type) {
        QEvent event(type);
        QCoreApplication::sendEvent(&window, &event);
    };
    send(QEvent::WindowActivate);

    launching = true;
    if (browserFocusedFirst)
        send(QEvent::WindowDeactivate);
    launching = false;
    picker.restore();
    if (!browserFocusedFirst)
        send(QEvent::WindowDeactivate);
    if (!window.isVisible()) {
        qCritical() << "A launch closed the picker, browser focused first:" << browserFocusedFirst;
        return false;
    }

    send(QEvent::WindowActivate);
    send(QEvent::WindowDeactivate); // a click outside
    if (window.isVisible()) {
        qCritical() << "The restored picker ignores a click outside";
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    QTemporaryDir config;
    const QString configHome = testConfigHome(config);
    if (configHome.isEmpty() || argc != 2)
        return 1;
    QGuiApplication app(argc, argv);
    return checkDiscovery(configHome) && checkIconPath(QString::fromLocal8Bit(argv[1]))
        && checkFocusToken() && checkDeactivation()
        && checkFocusAfterLaunch(true) && checkFocusAfterLaunch(false) ? 0 : 1;
}
