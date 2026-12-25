#include "settings.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

#include <optional>

namespace Luch {

namespace {

const QString kUi = QStringLiteral("ui");
const QString kShowDissection = QStringLiteral("showDissection");
const QString kLogPayload = QStringLiteral("logPayload");
const QString kMaxHops = QStringLiteral("maxHops");
const QString kPlugins = QStringLiteral("plugins");
constexpr int kDefaultMaxHops = 10;

QString configDir()
{
    return QStandardPaths::writableLocation(
               QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/luch");
}

QJsonObject withUiValue(QJsonObject document, const QString &key, const QJsonValue &value)
{
    QJsonObject ui = document.value(kUi).toObject();
    ui.insert(key, value);
    document.insert(kUi, ui);
    return document;
}

QJsonObject withValue(QJsonObject document, const QString &key, const QJsonValue &value)
{
    document.insert(key, value);
    return document;
}

QJsonObject withDefaults(QJsonObject document)
{
    if (!document.value(kUi).toObject().contains(kShowDissection))
        document = withUiValue(document, kShowDissection, false);
    if (!document.contains(kMaxHops))
        document.insert(kMaxHops, kDefaultMaxHops);
    if (!document.contains(kLogPayload))
        document.insert(kLogPayload, false);
    if (!document.contains(kPlugins))
        document.insert(kPlugins, QJsonObject());
    return document;
}

// Legacy convention (superseded): ~/.config/luch/plugins/<id>.json.
// Read once if present; entries missing from the plugins map are
// adopted wholesale ({"enabled": …, "inet": …} + plugin-specific keys).
QJsonObject withLegacyPluginConfigs(QJsonObject document)
{
    const QDir dir(configDir() + QStringLiteral("/plugins"));
    if (!dir.exists())
        return document;
    QJsonObject plugins = document.value(kPlugins).toObject();
    const QStringList sidecars =
        dir.entryList({QStringLiteral("*.json")}, QDir::Files,
                      QDir::Name);
    for (const QString &fileName : sidecars) {
        const QString id = fileName.chopped(
            QStringView(QStringLiteral(".json")).size());
        if (plugins.contains(id))
            continue;
        QFile file(dir.absoluteFilePath(fileName));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        if (doc.isObject())
            plugins.insert(id, doc.object());
    }
    document.insert(kPlugins, plugins);
    return document;
}

// Everything Luch reads from a settings document, filled in where missing.
QJsonObject completed(const QJsonObject &document)
{
    return withLegacyPluginConfigs(withDefaults(document));
}

struct StoredSettings {
    std::optional<QJsonObject> document; // unset when there is no usable file
    QString error; // set when the file exists but cannot be used
};

StoredSettings readStoredSettings(const QString &path)
{
    QFile file(path);
    if (!file.exists())
        return {};
    if (!file.open(QIODevice::ReadOnly))
        return {{}, file.errorString()};
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError)
        return {{}, file.errorString()};
    QJsonParseError parseError;
    const QJsonDocument stored = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return {{}, parseError.errorString()};
    if (!stored.isObject())
        return {{}, QStringLiteral("not a JSON object")};
    return {stored.object(), {}};
}

// Replaces the file as a whole. Returns an error, or nothing on success.
QString writeSettings(const QString &path, const QJsonObject &document)
{
    const QString dir = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(dir))
        return QStringLiteral("cannot create %1").arg(dir);
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    const QByteArray bytes = QJsonDocument(document).toJson(QJsonDocument::Indented);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()
        || !file.commit())
        return file.errorString();
    return {};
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

bool Settings::showDissection() const
{
    return m_document.value(kUi).toObject().value(kShowDissection).toBool();
}

bool Settings::logPayload() const
{
    return m_document.value(kLogPayload).toBool();
}

int Settings::maxHops() const
{
    return qMax(1, m_document.value(kMaxHops).toInt(kDefaultMaxHops));
}

QVariantMap Settings::pluginConfigs() const
{
    return m_document.value(kPlugins).toObject().toVariantMap();
}

void Settings::load()
{
    const StoredSettings stored = readStoredSettings(settingsPath());
    if (!stored.error.isEmpty()) {
        qWarning().noquote() << "luch: using default settings, cannot read"
                             << settingsPath() + QLatin1Char(':') << stored.error;
    }
    m_document = completed(stored.document.value_or(QJsonObject()));
}

void Settings::setShowDissection(bool on)
{
    if (showDissection() == on)
        return;
    store([on](const QJsonObject &document) {
        return withUiValue(document, kShowDissection, on);
    });
}

void Settings::setLogPayload(bool on)
{
    if (logPayload() == on)
        return;
    store([on](const QJsonObject &document) {
        return withValue(document, kLogPayload, on);
    });
}

void Settings::setMaxHops(int hops)
{
    const int capped = qMax(1, hops);
    if (maxHops() == capped)
        return;
    store([capped](const QJsonObject &document) {
        return withValue(document, kMaxHops, capped);
    });
}

bool Settings::save()
{
    return store([](const QJsonObject &document) { return document; });
}

bool Settings::store(const std::function<QJsonObject(QJsonObject)> &change)
{
    const QString path = settingsPath();
    // Change what is stored now: another Luch process may have saved since
    // this one read the file, or a manual edit may have left it unusable.
    const StoredSettings stored = readStoredSettings(path);
    QString error = stored.error;
    QJsonObject next;
    if (error.isEmpty()) {
        next = change(stored.document ? completed(*stored.document) : m_document);
        error = writeSettings(path, next);
    }
    if (!error.isEmpty()) {
        qWarning().noquote() << "luch: settings not saved to"
                             << path + QLatin1Char(':') << error;
        return false;
    }
    adopt(next);
    return true;
}

// Takes over a saved document and reports every value that differs.
void Settings::adopt(const QJsonObject &document)
{
    const bool details = showDissection();
    const bool log = logPayload();
    const int hops = maxHops();
    m_document = document;
    if (showDissection() != details)
        Q_EMIT showDissectionChanged();
    if (logPayload() != log)
        Q_EMIT logPayloadChanged();
    if (maxHops() != hops)
        Q_EMIT maxHopsChanged();
}

} // namespace Luch
