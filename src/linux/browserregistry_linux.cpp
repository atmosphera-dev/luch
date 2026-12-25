#include "platform.h"

#include <QDir>
#include <QFile>
#include <QSet>
#include <QStandardPaths>
#include <QTextStream>

namespace Luch {

namespace {

bool parseDesktopEntry(const QString &path, BrowserEntry &entry,
                       const QStringList &mimeMatches, bool &handlesTarget)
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
            entry.name = value;
        } else if (key == QLatin1String("Icon")) {
            entry.icon = value;
        } else if (key == QLatin1String("Exec")) {
            entry.exec = value;
        } else if (key == QLatin1String("MimeType")) {
            mimeTypes = value;
        } else if (key == QLatin1String("NoDisplay")) {
            noDisplay = (value.compare(QLatin1String("true"),
                                       Qt::CaseInsensitive) == 0);
        } else if (key == QLatin1String("Hidden")) {
            hidden = (value.compare(QLatin1String("true"),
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

} // namespace

QList<BrowserEntry> Platform::scanBrowsers(const QStringList &mimeMatches)
{
    QStringList dirs;
    const QString localDir =
        QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    dirs << localDir;
    for (const QString &dir :
         QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
        if (dir != localDir && !dirs.contains(dir))
            dirs << dir;
    }

    QList<BrowserEntry> browsers;
    QSet<QString> seenIds;
    for (const QString &dirPath : dirs) {
        const QDir dir(dirPath);
        const QStringList files = dir.entryList({QStringLiteral("*.desktop")},
                                                QDir::Files, QDir::Name);
        for (const QString &file : files) {
            const QString id = file.chopped(8); // strip ".desktop"
            if (seenIds.contains(id))
                continue;

            BrowserEntry entry;
            bool handlesTarget = false;
            if (!parseDesktopEntry(dir.absoluteFilePath(file), entry,
                                   mimeMatches, handlesTarget))
                continue;
            if (!handlesTarget)
                continue;
            if (entry.name.isEmpty() || entry.exec.isEmpty())
                continue;

            entry.id = id;
            seenIds.insert(id);
            browsers.append(entry);
        }
    }
    return browsers;
}

} // namespace Luch
