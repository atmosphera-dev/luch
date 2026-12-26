#include "nativepath_win.h"

#include <QDir>
#include <QtTest>

using namespace Luch;

class WindowsNativePathTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void pathsGetTheLongForm_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<QString>("expected");
        QTest::newRow("drive") << "C:/a b/c.json" << "\\\\?\\C:\\a b\\c.json";
        QTest::newRow("dots") << "C:/a/./b/../c.json" << "\\\\?\\C:\\a\\c.json";
        QTest::newRow("backslashes") << "C:\\a\\c.json" << "\\\\?\\C:\\a\\c.json";
        QTest::newRow("network share") << "//host/share/c.json"
                                       << "\\\\?\\UNC\\host\\share\\c.json";
        QTest::newRow("already long") << "\\\\?\\C:\\a\\c.json" << "\\\\?\\C:\\a\\c.json";
        QTest::newRow("relative")
            << "c.json"
            << QString("\\\\?\\" + QDir::toNativeSeparators(QDir::currentPath()) + "\\c.json");
    }

    void pathsGetTheLongForm()
    {
        QFETCH(QString, path);
        QFETCH(QString, expected);
        QCOMPARE(QString::fromStdWString(nativePath(path)), expected);
    }
};

QTEST_GUILESS_MAIN(WindowsNativePathTest)
#include "win-native-path.moc"
