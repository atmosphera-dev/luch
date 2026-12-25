#import <AppKit/AppKit.h>

#include "platform.h"

#include <QDir>
#include <QSet>
#include <QTemporaryFile>

namespace Luch::Platform {

namespace {

void appendBrowsers(NSURL *probe, QList<BrowserEntry> &browsers)
{
    QSet<QString> seen{QStringLiteral("app.atmosphera.luch"),
                       QString::fromNSString(NSBundle.mainBundle.bundleIdentifier)};
    NSWorkspace *workspace = NSWorkspace.sharedWorkspace;
    for (NSURL *app in [workspace URLsForApplicationsToOpenURL:probe]) {
        const QString id = QString::fromNSString([NSBundle bundleWithURL:app].bundleIdentifier);
        if (id.isEmpty() || seen.contains(id))
            continue;
        seen.insert(id);
        QString name = QString::fromNSString(
            [NSFileManager.defaultManager displayNameAtPath:app.path]);
        if (name.endsWith(QStringLiteral(".app"), Qt::CaseInsensitive))
            name.chop(4);
        const QString path = QString::fromNSString(app.path);
        browsers.append({id, name, path, path, QStringLiteral("system")});
    }
}

} // namespace

QList<BrowserEntry> scanBrowsers(const QStringList &mimeMatches)
{
    QList<BrowserEntry> browsers;
    @autoreleasepool {
        if (mimeMatches.contains(QStringLiteral("text/html"))) {
            // Launch Services resolves document handlers from an existing file.
            QTemporaryFile probe(QDir::temp().filePath(QStringLiteral("luch-XXXXXX.html")));
            if (probe.open()) {
                probe.write("<!doctype html><title>Luch</title>");
                probe.close();
                appendBrowsers([NSURL fileURLWithPath:probe.fileName().toNSString()], browsers);
            }
        } else {
            appendBrowsers([NSURL URLWithString:@"https://example.invalid/"], browsers);
        }
    }
    return browsers;
}

} // namespace Luch::Platform
