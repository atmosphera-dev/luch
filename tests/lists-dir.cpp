#include "listsdir.h"
#include "test-config-home.h"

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
    const QTemporaryDir config;
    const QString configHome = testConfigHome(config);
    if (configHome.isEmpty()) {
        qCritical() << "Cannot isolate list paths";
        return 1;
    }
    const QCoreApplication app(argc, argv);

    qunsetenv("LUCH_LISTS_DIR");
#ifdef Q_OS_MACOS
    const QString installed = QDir::cleanPath(QCoreApplication::applicationDirPath()
                                              + QStringLiteral("/../Resources/lists"));
#elif defined(Q_OS_WIN)
    const QString installed =
        QCoreApplication::applicationDirPath() + QStringLiteral("/lists");
#else
    const QString installed = QStringLiteral(LUCH_INSTALLED_LISTS_DIR);
#endif
    if (!checkListsDir(installed))
        return 1;

    const QString userDir = QDir(configHome).filePath(QStringLiteral("luch/lists"));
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
