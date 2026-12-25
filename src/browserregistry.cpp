#include "browserregistry.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>

namespace Luch {

namespace {

// Paths of all entries below dir, relative to it: top level first, then
// nested ones. QDir::System also lists links to /dev/null and dangling
// links, which users put there to mask an entry.
QStringList desktopEntryFiles(const QDir &dir)
{
    const QStringList pattern{QStringLiteral("*.desktop")};
    const QDir::Filters filters = QDir::Files | QDir::System;
    QStringList files = dir.entryList(pattern, filters, QDir::Name);

    QStringList nested;
    QDirIterator it(dir.path(), pattern, filters,
                    QDirIterator::Subdirectories
                        | QDirIterator::FollowSymlinks);
    while (it.hasNext()) {
        const QString file = dir.relativeFilePath(it.next());
        if (file.contains(QLatin1Char('/')))
            nested << file;
    }
    nested.sort();
    return files + nested;
}

// XDG desktop file ID without the suffix: "vendor/browser.desktop" is
// "vendor-browser".
QString desktopEntryId(const QString &relativeFile)
{
    QString id = relativeFile.chopped(8); // strip ".desktop"
    return id.replace(QLatin1Char('/'), QLatin1Char('-'));
}

} // namespace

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

    QSet<QString> shownIds;
    scanDesktopEntries(shownIds);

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

void BrowserRegistry::scanDesktopEntries(QSet<QString> &shownIds)
{
    // The first directory that has an ID owns it, even if its entry is not
    // shown. That is how a user hides or replaces a system entry.
    QSet<QString> claimedIds;
    QSet<QString> hiddenSet;
    for (const BrowserEntry &entry : m_config->browsers()) {
        if (entry.hidden)
            hiddenSet.insert(entry.id);
    }

    QStringList dirs;
    const QString localDir =
        QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    dirs << localDir;
    for (const QString &dir :
         QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
        if (dir != localDir && !dirs.contains(dir))
            dirs << dir;
    }

    for (const QString &dirPath : dirs) {
        const QDir dir(dirPath);
        for (const QString &file : desktopEntryFiles(dir)) {
            const QString id = desktopEntryId(file);
            if (claimedIds.contains(id))
                continue;
            claimedIds.insert(id);
            // Opening a device or pipe could block.
            if (!QFileInfo(dir.absoluteFilePath(file)).isFile())
                continue;

            Item item;
            bool handlesTarget = false;
            if (!parseDesktopEntry(dir.absoluteFilePath(file), item,
                                   m_mimeMatches, handlesTarget))
                continue;
            if (!handlesTarget)
                continue;
            if (item.name.isEmpty() || item.exec.isEmpty())
                continue;
            if (hiddenSet.contains(id))
                continue;

            item.id = id;
            shownIds.insert(id);
            m_items.append(item);
        }
    }
}

bool BrowserRegistry::parseDesktopEntry(const QString &path, Item &item,
                                        const QStringList &mimeMatches,
                                        bool &handlesTarget)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;

    bool inEntryGroup = false;
    bool noDisplay = false;
    bool hidden = false;
    QString tryExec;
    QString mimeTypes;

    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('['))) {
            inEntryGroup = (line == QLatin1String("[Desktop Entry]"));
            continue;
        }
        if (!inEntryGroup)
            continue;

        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        const QString key = line.left(eq).trimmed();
        const QString value = line.mid(eq + 1).trimmed();

        if (key == QLatin1String("Name")) {
            item.name = value;
        } else if (key == QLatin1String("Icon")) {
            item.iconName = value;
        } else if (key == QLatin1String("Exec")) {
            item.exec = value;
        } else if (key == QLatin1String("MimeType")) {
            mimeTypes = value;
        } else if (key == QLatin1String("NoDisplay")) {
            noDisplay = (value.compare(QLatin1String("true"),
                                       Qt::CaseInsensitive) == 0);
        } else if (key == QLatin1String("Hidden")) {
            hidden = (value.compare(QLatin1String("true"),
                                    Qt::CaseInsensitive) == 0);
        } else if (key == QLatin1String("DBusActivatable")) {
            item.dbusActivatable = (value.compare(QLatin1String("true"),
                                                  Qt::CaseInsensitive) == 0);
        } else if (key == QLatin1String("TryExec")) {
            tryExec = value;
        }
    }

    if (noDisplay || hidden)
        return false;
    if (!tryExec.isEmpty()
        && QStandardPaths::findExecutable(tryExec).isEmpty())
        return false;

    const QStringList mimeTypesFound =
        mimeTypes.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    handlesTarget = false;
    for (const QString &match : mimeMatches) {
        if (mimeTypesFound.contains(match)) {
            handlesTarget = true;
            break;
        }
    }
    return true;
}

} // namespace Luch
