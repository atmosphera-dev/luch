#include "browserregistry.h"

#include "platform.h"

#include <QRegularExpression>
#include <QSet>

namespace Luch {

BrowserRegistry::BrowserRegistry(Config *config,
                                 const QStringList &mimeMatches,
                                 QObject *parent)
    : QAbstractListModel(parent)
    , m_config(config)
    , m_mimeMatches(mimeMatches)
{
    rebuild();
}

int BrowserRegistry::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QVariant BrowserRegistry::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size())
        return {};

    const Item &item = m_items.at(index.row());
    switch (role) {
    case IdRole:
        return item.id;
    case NameRole:
        return item.name;
    case IconNameRole:
        return item.iconName;
    case ExecRole:
        return item.exec;
    case ShortcutHintRole:
        return item.shortcut;
    default:
        return {};
    }
}

QHash<int, QByteArray> BrowserRegistry::roleNames() const
{
    return {
        {IdRole, "id"},
        {NameRole, "name"},
        {IconNameRole, "iconName"},
        {ExecRole, "exec"},
        {ShortcutHintRole, "shortcutHint"},
    };
}

QString BrowserRegistry::execAt(int row) const
{
    return (row >= 0 && row < m_items.size()) ? m_items.at(row).exec
                                              : QString();
}

QString BrowserRegistry::idAt(int row) const
{
    return (row >= 0 && row < m_items.size()) ? m_items.at(row).id
                                              : QString();
}

bool BrowserRegistry::dbusActivatableAt(int row) const
{
    return row >= 0 && row < m_items.size() && m_items.at(row).dbusActivatable;
}

int BrowserRegistry::indexForShortcutHint(const QString &hint) const
{
    if (hint.size() != 1)
        return -1;
    const QString wanted = hint.toUpper();
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items.at(i).shortcut == wanted)
            return i;
    return -1;
}

// Mnemonic launch letters, assigned in display order: word-initial
// letters of the name first (splitting on non-letters and camelCase
// boundaries, so "LibreWolf" tries L then W), then every letter of the
// name left to right, then the first free A–Z. Deterministic per list.
void BrowserRegistry::assignShortcuts()
{
    QSet<QString> taken;
    static const QRegularExpression wordBoundary(
        QStringLiteral("(?<=[a-z])(?=[A-Z])|[^A-Za-z]+"));
    for (Item &item : m_items) {
        QStringList candidates;
        for (const QString &word :
             item.name.split(wordBoundary, Qt::SkipEmptyParts))
            candidates << word.left(1).toUpper();
        for (const QChar &c : item.name) {
            const QChar up = c.toUpper();
            if (up >= QLatin1Char('A') && up <= QLatin1Char('Z'))
                candidates << QString(up);
        }
        for (char16_t u = u'A'; u <= u'Z'; ++u)
            candidates << QString(QChar(u));
        for (const QString &c : candidates) {
            if (!taken.contains(c)) {
                taken.insert(c);
                item.shortcut = c;
                break;
            }
        }
    }
}

void BrowserRegistry::setMimeMatches(const QStringList &mimeMatches)
{
    if (mimeMatches == m_mimeMatches)
        return;
    m_mimeMatches = mimeMatches;
    rebuild();
}

void BrowserRegistry::rebuild()
{
    beginResetModel();
    m_items.clear();

    QSet<QString> hiddenIds;
    for (const BrowserEntry &entry : m_config->browsers()) {
        if (entry.hidden)
            hiddenIds.insert(entry.id);
    }

    QSet<QString> shownIds;
    for (const BrowserEntry &entry : Platform::scanBrowsers(m_mimeMatches)) {
        if (hiddenIds.contains(entry.id))
            continue;
        shownIds.insert(entry.id);
        m_items.append({entry.id, entry.name, entry.icon, entry.exec, {},
                        entry.dbusActivatable});
    }

    for (const BrowserEntry &entry : m_config->browsers()) {
        if (entry.source != QLatin1String("manual"))
            continue;
        if (entry.hidden)
            continue;
        if (shownIds.contains(entry.id))
            continue;
        shownIds.insert(entry.id);
        m_items.append({entry.id, entry.name, entry.icon, entry.exec, {}});
    }

    assignShortcuts();
    endResetModel();
}

} // namespace Luch
