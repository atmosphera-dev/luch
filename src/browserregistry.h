#pragma once

#include <QAbstractListModel>
#include <QSet>
#include <QVector>

#include "config.h"

namespace Luch {

class BrowserRegistry : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role {
        IdRole = Qt::UserRole,
        NameRole,
        IconNameRole,
        ExecRole,
        ShortcutHintRole,
    };
    Q_ENUM(Role)

    explicit BrowserRegistry(Config *config,
                             const QStringList &mimeMatches =
                                 {QStringLiteral("x-scheme-handler/http")},
                             QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE QString execAt(int row) const;
    Q_INVOKABLE QString idAt(int row) const;
    // Only what a desktop entry itself declares; never true for manual entries.
    Q_INVOKABLE bool dbusActivatableAt(int row) const;
    Q_INVOKABLE int indexForShortcutHint(const QString &hint) const;

    void setMimeMatches(const QStringList &mimeMatches);

private:
    struct Item {
        QString id;
        QString name;
        QString iconName;
        QString exec;
        QString shortcut; // mnemonic launch letter (A–Z), assigned in rebuild()
        bool dbusActivatable = false;
    };

    void rebuild();
    void assignShortcuts();
    void scanDesktopEntries(QSet<QString> &shownIds);
    static bool parseDesktopEntry(const QString &path, Item &item,
                                  const QStringList &mimeMatches,
                                  bool &handlesTarget);

    Config *m_config = nullptr;
    QStringList m_mimeMatches;
    QVector<Item> m_items;
};

} // namespace Luch
