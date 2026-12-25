#include "settings.h"
#include "settingsaction.h"
#include "test-config-home.h"

#include <QAction>
#include <QDebug>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>

namespace {

void collectSwitches(QQuickItem *item, QList<QQuickItem *> &found)
{
    if (item->property("on").isValid())
        found.append(item);
    const auto children = item->childItems();
    for (QQuickItem *child : children)
        collectSwitches(child, found);
}

void click(QQuickWindow *window, QQuickItem *item)
{
    const QPointF at = item->mapToScene({item->width() / 2, item->height() / 2});
    for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        QMouseEvent event(type, at, at, window->mapToGlobal(at), Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                          Qt::NoModifier);
        QCoreApplication::sendEvent(window, &event);
    }
}

// Both controls of both settings end up at `expected` after being used once.
bool checkControls(const QString &uiDir, bool expected)
{
    Luch::Settings settings;
    QAction details, log;
    Luch::bindSettingAction(details, settings, &Luch::Settings::showDissection,
                            &Luch::Settings::setShowDissection,
                            &Luch::Settings::showDissectionChanged);
    Luch::bindSettingAction(log, settings, &Luch::Settings::logPayload,
                            &Luch::Settings::setLogPayload,
                            &Luch::Settings::logPayloadChanged);
    for (QAction *action : {&details, &log}) {
        action->trigger();
        if (action->isChecked() != expected) {
            qCritical() << "Menu entry does not show the saved value, expected" << expected;
            return false;
        }
    }
    settings.setShowDissection(false);
    settings.setLogPayload(false);

    QQmlApplicationEngine engine;
    engine.setInitialProperties({{QStringLiteral("preferences"), QVariant::fromValue(&settings)}});
    engine.load(QUrl::fromLocalFile(uiDir + QStringLiteral("/SettingsWindow.qml")));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (!window)
        return false;
    QList<QQuickItem *> switches;
    collectSwitches(window->contentItem(), switches);
    if (switches.size() != 2) {
        qCritical() << "Expected two switches, found" << switches.size();
        return false;
    }
    for (QQuickItem *control : std::as_const(switches)) {
        click(window, control);
        if (control->property("on").toBool() != expected) {
            qCritical() << "Switch does not show the saved value, expected" << expected;
            return false;
        }
    }
    return settings.showDissection() == expected && settings.logPayload() == expected;
}

// Using one menu entry also updates an entry that another process changed.
bool checkOtherProcess()
{
    Luch::Settings settings, other;
    QAction details, log;
    Luch::bindSettingAction(details, settings, &Luch::Settings::showDissection,
                            &Luch::Settings::setShowDissection,
                            &Luch::Settings::showDissectionChanged);
    Luch::bindSettingAction(log, settings, &Luch::Settings::logPayload,
                            &Luch::Settings::setLogPayload,
                            &Luch::Settings::logPayloadChanged);
    const bool logged = settings.logPayload();
    other.setLogPayload(!logged);
    details.trigger();
    if (log.isChecked() == logged || settings.logPayload() == logged
        || Luch::Settings().logPayload() == logged) {
        qCritical() << "Menu entry does not show what another process saved";
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    const QTemporaryDir config;
    if (testConfigHome(config).isEmpty() || argc != 2)
        return 1;
    const QGuiApplication app(argc, argv);
    const QString uiDir = QString::fromLocal8Bit(argv[1]);
    if (!checkControls(uiDir, true) || !checkOtherProcess())
        return 1;

    // Settings refuse to replace this file, so no control may keep its change.
    QFile broken(Luch::Settings::settingsPath());
    if (!broken.open(QIODevice::WriteOnly) || broken.write("{") != 1)
        return 1;
    broken.close();
    return checkControls(uiDir, false) ? 0 : 1;
}
