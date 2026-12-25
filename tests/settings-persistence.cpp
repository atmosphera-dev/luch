#include "settings.h"
#include "test-config-home.h"

#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <csignal>
#include <sys/resource.h>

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

static QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

static bool writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

// Every change is refused: old values, no signals, the same bytes on disk.
static bool checkRefusedChanges(Luch::Settings &settings, const QString &path, const char *when)
{
    const QByteArray stored = readFile(path);
    const bool details = settings.showDissection();
    const bool log = settings.logPayload();
    const int hops = settings.maxHops();
    int changes = 0;
    const auto count = [&changes] { ++changes; };
    QObject::connect(&settings, &Luch::Settings::showDissectionChanged, count);
    QObject::connect(&settings, &Luch::Settings::logPayloadChanged, count);
    QObject::connect(&settings, &Luch::Settings::maxHopsChanged, count);
    settings.setShowDissection(!details);
    settings.setLogPayload(!log);
    settings.setMaxHops(hops + 1);
    settings.save();
    if (changes != 0 || settings.showDissection() != details
        || settings.logPayload() != log || settings.maxHops() != hops) {
        qCritical() << "Published an unsaved value:" << when;
        return false;
    }
    if (readFile(path) != stored) {
        qCritical() << "Changed the settings file:" << when;
        return false;
    }
    return true;
}

static bool checkFailedWrite(const QString &path)
{
    if (!writeFile(path, R"({"maxHops": 4, "logPayload": true})"))
        return false;
    Luch::Settings settings;
    rlimit limit{};
    getrlimit(RLIMIT_FSIZE, &limit);
    const rlimit none{0, limit.rlim_max};
    std::signal(SIGXFSZ, SIG_IGN);
    setrlimit(RLIMIT_FSIZE, &none);
    const bool refused = checkRefusedChanges(settings, path, "disk full");
    setrlimit(RLIMIT_FSIZE, &limit);
    settings.setShowDissection(true);
    return refused && settings.maxHops() == 4 && checkStoredState(path, true);
}

static bool checkUnusableFile(const QString &path)
{
    const QByteArray broken = R"({"ui": {"showDissection": true}, "maxHops": )";
    for (const QByteArray &bytes : {broken, QByteArray("[1, 2]"), QByteArray()}) {
        if (!writeFile(path, bytes))
            return false;
        Luch::Settings settings;
        if (!checkRefusedChanges(settings, path, "file is not valid settings JSON"))
            return false;
    }

    if (!writeFile(path, R"({"maxHops": 4})"))
        return false;
    Luch::Settings settings;
    if (!writeFile(path, broken)
        || !checkRefusedChanges(settings, path, "file broken after it was loaded"))
        return false;

    // Once the file is repaired, a change keeps its contents.
    Luch::Settings repaired;
    if (!writeFile(path, R"({"maxHops": 4})"))
        return false;
    repaired.setShowDissection(true);
    if (!checkStoredState(path, true) || Luch::Settings().maxHops() != 4
        || repaired.maxHops() != 4) {
        qCritical() << "Lost the contents of a repaired file:" << readFile(path);
        return false;
    }

    if (!writeFile(path, R"({"maxHops": 4})") || !QFile::setPermissions(path, {}))
        return false;
    // Root can read the file anyway.
    if (QFile unreadable(path); !unreadable.open(QIODevice::ReadOnly)) {
        Luch::Settings blind;
        blind.setMaxHops(7);
        if (blind.maxHops() != 10) {
            qCritical() << "Published a value over an unreadable file";
            return false;
        }
    }
    return QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner)
        && readFile(path) == R"({"maxHops": 4})";
}

static bool checkUnknownKeys(const QString &path)
{
    if (!writeFile(path, R"({"future": {"a": [1, 2]}, "ui": {"accent": "cyan"},
                             "plugins": {"debounce": {"enabled": false, "custom": 5}}})"))
        return false;
    Luch::Settings settings;
    settings.setShowDissection(true);
    settings.setMaxHops(3);
    const QJsonObject expected = QJsonDocument::fromJson(
        R"({"future": {"a": [1, 2]}, "ui": {"accent": "cyan", "showDissection": true},
            "plugins": {"debounce": {"enabled": false, "custom": 5}},
            "maxHops": 3, "logPayload": false})").object();
    if (QJsonDocument::fromJson(readFile(path)).object() != expected) {
        qCritical() << "Lost settings keys:" << readFile(path);
        return false;
    }
    return true;
}

// Two Settings objects on one file stand for two processes.
static bool checkOtherProcess(const QString &path)
{
    if (!writeFile(path, R"({"logPayload": true, "maxHops": 4,
                             "plugins": {"debounce": {"enabled": true}}})"))
        return false;
    Luch::Settings tray;
    Luch::Settings picker;
    QStringList changes;
    QObject::connect(&picker, &Luch::Settings::showDissectionChanged,
                     [&] { changes.append(QStringLiteral("details")); });
    QObject::connect(&picker, &Luch::Settings::logPayloadChanged,
                     [&] { changes.append(QStringLiteral("log")); });
    QObject::connect(&picker, &Luch::Settings::maxHopsChanged,
                     [&] { changes.append(QStringLiteral("hops")); });
    tray.setLogPayload(false);
    picker.setShowDissection(true);
    if (Luch::Settings().logPayload() || picker.logPayload()
        || !checkStoredState(path, true)
        || changes != QStringList{QStringLiteral("details"), QStringLiteral("log")}) {
        qCritical() << "Lost a value saved by another process:" << readFile(path) << changes;
        return false;
    }

    if (!writeFile(path, R"({"plugins": {"debounce": {"enabled": false, "custom": 5}}})"))
        return false;
    picker.setMaxHops(3);
    const QVariantMap plugins{{QStringLiteral("debounce"),
        QVariantMap{{QStringLiteral("enabled"), false}, {QStringLiteral("custom"), 5}}}};
    if (Luch::Settings().pluginConfigs() != plugins || picker.pluginConfigs() != plugins
        || picker.showDissection() || picker.maxHops() != 3) {
        qCritical() << "Lost a plugin entry changed on disk:" << readFile(path);
        return false;
    }

    // Without a file, the remembered values are saved again.
    if (!QFile::remove(path))
        return false;
    picker.setLogPayload(true);
    return picker.maxHops() == 3 && Luch::Settings().maxHops() == 3
        && Luch::Settings().logPayload() && Luch::Settings().pluginConfigs() == plugins;
}

int main(int argc, char **argv)
{
    const QTemporaryDir config;
    const QString configHome = testConfigHome(config);
    if (configHome.isEmpty()) {
        qCritical() << "Cannot isolate settings paths";
        return 1;
    }
    const QCoreApplication app(argc, argv);

    const auto path = Luch::Settings::settingsPath();
    Luch::Settings settings;
    if (path != QDir(configHome).filePath(QStringLiteral("luch/settings.json"))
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

    const bool failedWrite = checkFailedWrite(path);
    const bool unusable = checkUnusableFile(path);
    const bool unknownKeys = checkUnknownKeys(path);
    const bool otherProcess = checkOtherProcess(path);
    return failedWrite && unusable && unknownKeys && otherProcess ? 0 : 1;
}
