#pragma once

#include <QObject>
#include <QString>
#include <QVector>

namespace Luch {

struct BrowserEntry {
    QString id;
    QString name;
    QString exec;
    QString icon;
    QString source;
    bool hidden = false;
    bool dbusActivatable = false; // only from the platform's own entry
};

class Config : public QObject
{
    Q_OBJECT

public:
    explicit Config(QObject *parent = nullptr);

    const QVector<BrowserEntry> &browsers() const;
    bool focusFollowOnOpen() const;
    static QString configPath();

private:
    void load();

    QVector<BrowserEntry> m_browsers;
    bool m_focusFollowOnOpen = true;
};

} // namespace Luch
