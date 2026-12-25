#pragma once

#include <QJsonObject>
#include <QObject>
#include <QVariantMap>

#include <functional>

namespace Luch {

// Unified settings, owned by the minimal settings daemon:
// ~/.config/luch/settings.json
//   {"ui": {"showDissection": false},
//    "maxHops": 10,
//    "logPayload": false,
//    "plugins": {"<id>": {"enabled": true, "inet": false}}}
//
// config.json stays purely user-authored (browsers / rules / focus).
// Pickers are short-lived and read settings at startup — they never
// write. Migration: per-plugin ~/.config/luch/plugins/<id>.json files
// (the superseded url-cleaning convention) are read once if present
// and merged into the plugins map.
//
// A change takes effect only once it is on disk; otherwise the old value
// stays. A settings file that exists but cannot be read or parsed is never
// overwritten, and unknown keys are kept.
class Settings : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool showDissection READ showDissection
               WRITE setShowDissection NOTIFY showDissectionChanged)
    Q_PROPERTY(bool logPayload READ logPayload WRITE setLogPayload
               NOTIFY logPayloadChanged)
    Q_PROPERTY(int maxHops READ maxHops WRITE setMaxHops NOTIFY
               maxHopsChanged)

public:
    explicit Settings(QObject *parent = nullptr);

    static QString settingsPath();

    bool showDissection() const;
    void setShowDissection(bool on);

    bool logPayload() const;
    void setLogPayload(bool on);

    int maxHops() const;
    void setMaxHops(int hops);

    // {"<id>": {"enabled": …, "inet": …, …plugin-specific keys}}
    QVariantMap pluginConfigs() const;

    // Materializes settings.json (also persists the one-time migration
    // of legacy per-plugin files). The daemon calls this at startup;
    // toggles save implicitly. Returns false when nothing was written.
    Q_INVOKABLE bool save();

Q_SIGNALS:
    void showDissectionChanged();
    void logPayloadChanged();
    void maxHopsChanged();

private:
    void load();
    bool store(const std::function<QJsonObject(QJsonObject)> &change);
    void adopt(const QJsonObject &document);

    QJsonObject m_document;
};

} // namespace Luch
