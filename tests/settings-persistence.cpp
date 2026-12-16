#include "settings.h"

#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

static bool checkStoredState(const QString &path, bool expected)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qCritical() << "Cannot read saved settings:" << path << file.errorString();
        return false;
    }
    const auto config = QJsonDocument::fromJson(file.readAll()).object();
    const auto saved = config.value(QStringLiteral("ui")).toObject()
                           .value(QStringLiteral("showDissection"));
    if (saved != QJsonValue(expected) || Luch::Settings().showDissection() != expected) {
        qCritical() << "Wrong showDissection value on disk or after reload:" << saved
                    << "expected" << expected;
        return false;
    }
    return true;
}

int main(int argc, char **argv)
{
    const QCoreApplication app(argc, argv);
    const QTemporaryDir config;
    if (!config.isValid() || !qputenv("XDG_CONFIG_HOME", QFile::encodeName(config.path()))) {
        qCritical() << "Cannot isolate XDG_CONFIG_HOME:" << config.errorString();
        return 1;
    }

    const auto path = Luch::Settings::settingsPath();
    Luch::Settings settings;
    if (path != config.filePath(QStringLiteral("luch/settings.json"))
        || QFile::exists(path) || settings.showDissection()) {
        qCritical() << "Expected a fresh configuration with URL details closed:" << path;
        return 1;
    }

    QList<bool> changes;
    QObject::connect(&settings, &Luch::Settings::showDissectionChanged,
                     [&] { changes.append(settings.showDissection()); });
    settings.setShowDissection(true);
    if (changes != QList<bool>{true} || !checkStoredState(path, true))
        return 1;

    settings.setShowDissection(false);
    if (changes != QList<bool>{true, false} || !checkStoredState(path, false))
        return 1;

    return 0;
}
