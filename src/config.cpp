#include "config.h"

#include "atomicjson.h"

#include <QDebug>
#include <QJsonArray>
#include <QStandardPaths>

namespace Luch {

namespace {

QJsonObject defaultConfig()
{
    QJsonObject root;
    root[QStringLiteral("version")] = 1;
    root[QStringLiteral("ui")] = QJsonObject{
        {QStringLiteral("accent"), QStringLiteral("cyan")},
        {QStringLiteral("theme"), QStringLiteral("light")},
    };
    root[QStringLiteral("browsers")] = QJsonArray();
    root[QStringLiteral("rules")] = QJsonArray();
    root[QStringLiteral("focus")] = QJsonObject{
        {QStringLiteral("followOnOpen"), true},
    };
    return root;
}

} // namespace

Config::Config(QObject *parent)
    : QObject(parent)
{
    load();
}

const QVector<BrowserEntry> &Config::browsers() const
{
    return m_browsers;
}

bool Config::focusFollowOnOpen() const
{
    return m_focusFollowOnOpen;
}

QString Config::configPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/luch/config.json");
}

void Config::load()
{
    const JsonRead stored = readOrCreateJson(configPath(), defaultConfig());
    if (stored.state != JsonRead::Valid) {
        qWarning().noquote() << "luch: cannot use config:" << stored.error;
        return;
    }

    const QJsonObject &root = stored.document;
    const QJsonObject focus = root.value(QStringLiteral("focus")).toObject();
    m_focusFollowOnOpen =
        focus.value(QStringLiteral("followOnOpen")).toBool(true);

    for (const QJsonValue &value : root.value(QStringLiteral("browsers")).toArray()) {
        const QJsonObject obj = value.toObject();
        BrowserEntry entry;
        entry.id = obj.value(QStringLiteral("id")).toString();
        entry.name = obj.value(QStringLiteral("name")).toString();
        entry.exec = obj.value(QStringLiteral("exec")).toString();
        entry.icon = obj.value(QStringLiteral("icon")).toString();
        entry.source = obj.value(QStringLiteral("source")).toString();
        entry.hidden = obj.value(QStringLiteral("hidden")).toBool();
        if (entry.id.isEmpty())
            continue;
        m_browsers.append(entry);
    }

    const QJsonArray rules = root.value(QStringLiteral("rules")).toArray();
    if (!rules.isEmpty())
        qInfo().noquote() << QStringLiteral(
            "luch: config contains %1 rule(s) — rules are a v2 feature, ignored")
            .arg(rules.size());
}

} // namespace Luch
