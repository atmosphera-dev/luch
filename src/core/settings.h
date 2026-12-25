#pragma once

#include <QJsonObject>
#include <QObject>
#include <QVariantMap>

#include <functional>

namespace Luch {

// Unified settings: ~/.config/luch/settings.json
//   {"ui": {"showDissection": false},
//    "maxHops": 10,
//    "logPayload": false,
//    "plugins": {"<id>": {"enabled": true, "inet": false}}}
//
// config.json stays purely user-authored (browsers / rules / focus).
// The daemon, the settings window and every picker may write at any time, so
// a change is applied to the file as it is now, never to a remembered copy.
// Migration: per-plugin ~/.config/luch/plugins/<id>.json files (the
// superseded url-cleaning convention) are merged into the plugins map where
// it has no entry of its own.
class Settings : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool showDissection READ showDissection
               WRITE setShowDissection NOTIFY showDissectionChanged)
    Q_PROPERTY(bool logPayload READ logPayload WRITE setLogPayload
               NOTIFY logPayloadChanged)
    Q_PROPERTY(int maxHops READ maxHops WRITE setMaxHops NOTIFY
               maxHopsChanged)
    // Why settings could not be read or stored, or "".
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    explicit Settings(QObject *parent = nullptr);

    static QString settingsPath();

    QString errorString() const { return m_error; }

    // A rejected change leaves the value as it was and sets errorString.
    bool showDissection() const { return m_ui.showDissection; }
    void setShowDissection(bool on);

    bool logPayload() const { return m_logPayload; }
    void setLogPayload(bool on);

    int maxHops() const { return m_maxHops; }
    void setMaxHops(int hops);

    // {"<id>": {"enabled": …, "inet": …, …plugin-specific keys}}
    QVariantMap pluginConfigs() const { return m_plugins; }

    // Stores a missing settings.json or a pending migration, and leaves a
    // complete file alone. The daemon calls this at startup.
    Q_INVOKABLE bool save();

    // Takes over changes made to the file elsewhere. A file that cannot be read
    // means the defaults, as at startup, and errorString says why: the values in
    // memory may allow what the user has just turned off.
    void reload();

Q_SIGNALS:
    void showDissectionChanged();
    void logPayloadChanged();
    void maxHopsChanged();
    void errorStringChanged();

private:
    using Delta = std::function<void(QJsonObject &)>;

    void load();
    bool commit(const Delta &delta);
    void publish(const QJsonObject &effective);
    void installDocument(const QJsonObject &effective);
    void setError(const QString &error);

    QString m_error;
    struct Ui {
        bool showDissection = false;
    } m_ui;
    int m_maxHops = 10;
    bool m_logPayload = false;
    QVariantMap m_plugins;
};

} // namespace Luch
