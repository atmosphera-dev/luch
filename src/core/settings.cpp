#include "settings.h"

#include "atomicjson.h"

#include <QDebug>
#include <QDir>
#include <QLockFile>
#include <QStandardPaths>

namespace Luch {

namespace {

constexpr int kDefaultMaxHops = 10;
constexpr int kLockWaitMs = 2000;

QString configDir()
{
    return QStandardPaths::writableLocation(
               QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/luch");
}

QJsonObject defaultSettings()
{
    return {
        {QStringLiteral("ui"),
         QJsonObject{{QStringLiteral("showDissection"), false}}},
        {QStringLiteral("maxHops"), kDefaultMaxHops},
        {QStringLiteral("logPayload"), false},
        {QStringLiteral("plugins"), QJsonObject{}},
    };
}

// Editing inside a section of the wrong type would throw its content away.
JsonRead readSettings(const QString &path)
{
    const JsonRead stored = readJsonObject(path);
    if (stored.state != JsonRead::Valid)
        return stored;
    for (const QString &key :
         {QStringLiteral("ui"), QStringLiteral("plugins")}) {
        if (stored.document.contains(key)
            && !stored.document.value(key).isObject())
            return {JsonRead::Failed, {},
                    QStringLiteral("%1: \"%2\" is not a JSON object")
                        .arg(path, key)};
    }
    return stored;
}

// Where the folders for settings and for plugins are the same, as on Windows, the
// manifests of plugins lie among the legacy files.
bool isPluginManifest(const QJsonObject &document)
{
    return document.contains(QStringLiteral("id"))
        && document.contains(QStringLiteral("phase"));
}

// Legacy convention (superseded): ~/.config/luch/plugins/<id>.json.
// Entries missing from the plugins map are adopted wholesale
// ({"enabled": ..., "inet": ...} + plugin-specific keys).
void adoptLegacyPlugins(QJsonObject &document)
{
    QJsonObject plugins =
        document.value(QStringLiteral("plugins")).toObject();
    const qsizetype known = plugins.size();
    const QDir dir(configDir() + QStringLiteral("/plugins"));
    const QStringList sidecars =
        dir.entryList({QStringLiteral("*.json")}, QDir::Files,
                      QDir::Name);
    for (const QString &fileName : sidecars) {
        const QString id = fileName.chopped(
            QStringView(QStringLiteral(".json")).size());
        if (plugins.contains(id))
            continue;
        const JsonRead legacy =
            readJsonObject(dir.absoluteFilePath(fileName));
        if (legacy.state == JsonRead::Valid && !isPluginManifest(legacy.document))
            plugins.insert(id, legacy.document);
    }
    if (plugins.size() != known)
        document.insert(QStringLiteral("plugins"), plugins);
}

// A migration that is not stored yet still applies to this process.
QJsonObject withLegacyPlugins(QJsonObject document)
{
    adoptLegacyPlugins(document);
    return document;
}

// What applies while the file cannot be read: the defaults. Of the legacy files
// only a plugin turned off counts, because the broken file may have turned off
// what they allow.
QJsonObject brokenFileSettings()
{
    QJsonObject document = defaultSettings();
    const QJsonObject legacy = withLegacyPlugins(document)
                                   .value(QStringLiteral("plugins")).toObject();
    QJsonObject restrictions;
    for (auto it = legacy.begin(); it != legacy.end(); ++it) {
        const QJsonValue enabled =
            it.value().toObject().value(QStringLiteral("enabled"));
        if (enabled == QJsonValue(false))
            restrictions.insert(
                it.key(), QJsonObject{{QStringLiteral("enabled"), false}});
    }
    document.insert(QStringLiteral("plugins"), restrictions);
    return document;
}

// Runs one change against the file as it is now. The lock keeps another
// Luch process from storing a change between the read and the write.
bool storeDelta(const QString &path,
                const std::function<void(QJsonObject &)> &delta,
                QJsonObject &committed, QString &error)
{
    if (!QDir().mkpath(configDir())) {
        error = QStringLiteral("cannot create directory %1").arg(configDir());
        return false;
    }
    QLockFile lock(path + QStringLiteral(".lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(kLockWaitMs)) {
        error = lock.error() == QLockFile::LockFailedError
            ? QStringLiteral("%1 is in use by another process").arg(path)
            : QStringLiteral("cannot create %1").arg(lock.fileName());
        return false;
    }

    const JsonRead stored = readSettings(path);
    if (stored.state == JsonRead::Failed) {
        error = stored.error;
        return false;
    }
    QJsonObject document = stored.document;
    if (stored.state == JsonRead::Missing) {
        document = defaultSettings();
        adoptLegacyPlugins(document);
    }
    delta(document);
    if ((stored.state == JsonRead::Missing || document != stored.document)
        && !writeJsonAtomically(path, document, error))
        return false;
    committed = document;
    return true;
}

} // namespace

Settings::Settings(QObject *parent)
    : QObject(parent)
{
    load();
}

QString Settings::settingsPath()
{
    return configDir() + QStringLiteral("/settings.json");
}

void Settings::load()
{
    const JsonRead stored = readSettings(settingsPath());
    if (stored.state == JsonRead::Failed) {
        setError(tr("Cannot read settings: %1").arg(stored.error));
        installDocument(brokenFileSettings());
        return;
    }
    installDocument(withLegacyPlugins(stored.document));
}

void Settings::reload()
{
    const JsonRead stored = readSettings(settingsPath());
    if (stored.state == JsonRead::Failed) {
        setError(tr("Cannot read settings: %1").arg(stored.error));
        publish(brokenFileSettings());
        return;
    }
    setError({});
    publish(withLegacyPlugins(stored.document));
}

void Settings::installDocument(const QJsonObject &effective)
{
    m_ui.showDissection = effective.value(QStringLiteral("ui")).toObject()
                              .value(QStringLiteral("showDissection"))
                              .toBool();
    m_logPayload = effective.value(QStringLiteral("logPayload")).toBool();
    m_maxHops = qMax(1, effective.value(QStringLiteral("maxHops"))
                            .toInt(kDefaultMaxHops));
    m_plugins =
        effective.value(QStringLiteral("plugins")).toObject().toVariantMap();
}

// The committed file can carry changes other processes made, so any
// property may differ, not only the one this change was about.
void Settings::publish(const QJsonObject &effective)
{
    const bool hadDissection = m_ui.showDissection;
    const bool hadLogPayload = m_logPayload;
    const int hadMaxHops = m_maxHops;
    installDocument(effective);
    const bool dissectionChanged = m_ui.showDissection != hadDissection;
    const bool logChanged = m_logPayload != hadLogPayload;
    const bool hopsChanged = m_maxHops != hadMaxHops;
    if (dissectionChanged)
        Q_EMIT showDissectionChanged();
    if (logChanged)
        Q_EMIT logPayloadChanged();
    if (hopsChanged)
        Q_EMIT maxHopsChanged();
}

void Settings::setError(const QString &error)
{
    if (!error.isEmpty())
        qWarning().noquote() << "luch:" << error;
    if (m_error == error)
        return;
    m_error = error;
    Q_EMIT errorStringChanged();
}

bool Settings::commit(const Delta &delta)
{
    QJsonObject committed;
    QString error;
    if (!storeDelta(settingsPath(), delta, committed, error)) {
        setError(tr("Settings not saved: %1").arg(error));
        return false;
    }
    setError({});
    publish(withLegacyPlugins(committed));
    return true;
}

// The setters do not compare with the value in memory: it may be stale.
void Settings::setShowDissection(bool on)
{
    commit([on](QJsonObject &document) {
        QJsonObject ui = document.value(QStringLiteral("ui")).toObject();
        ui.insert(QStringLiteral("showDissection"), on);
        document.insert(QStringLiteral("ui"), ui);
    });
}

void Settings::setLogPayload(bool on)
{
    commit([on](QJsonObject &document) {
        document.insert(QStringLiteral("logPayload"), on);
    });
}

void Settings::setMaxHops(int hops)
{
    commit([hops](QJsonObject &document) {
        document.insert(QStringLiteral("maxHops"), qMax(1, hops));
    });
}

bool Settings::save()
{
    return commit(adoptLegacyPlugins);
}

} // namespace Luch
