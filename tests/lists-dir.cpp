#include "listsdir.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

namespace {

bool checkListsDir(const QString &expected)
{
    const QString actual = Luch::listsDir();
    if (actual == expected)
        return true;
    qCritical() << "Expected lists directory" << expected << "but got" << actual;
    return false;
}

} // namespace

int main(int argc, char **argv)
{
    const QCoreApplication app(argc, argv);
    const QTemporaryDir config;
    if (!config.isValid())
        return 1;

    qputenv("XDG_CONFIG_HOME", QFile::encodeName(config.path()));
    qunsetenv("LUCH_LISTS_DIR");
    if (!checkListsDir(QStringLiteral(LUCH_INSTALLED_LISTS_DIR)))
        return 1;

    const QString userDir = config.filePath(QStringLiteral("luch/lists"));
    if (!QDir().mkpath(userDir) || !checkListsDir(userDir))
        return 1;

    // An explicit override wins, even if that directory does not exist.
    const QString overrideDir = config.filePath(QStringLiteral("override"));
    qputenv("LUCH_LISTS_DIR", QFile::encodeName(overrideDir));
    if (!checkListsDir(overrideDir))
        return 1;

    qputenv("LUCH_LISTS_DIR", QByteArray(""));
    return checkListsDir(userDir) ? 0 : 1;
}
