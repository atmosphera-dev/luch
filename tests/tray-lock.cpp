#include "traylock.h"

#include <QFile>
#include <QLockFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

#include <cstdlib>
#include <memory>

using namespace Luch;

class TrayLockTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;
    QString path() const { return m_dir->filePath(QStringLiteral("not/there/yet/tray.lock")); }

private Q_SLOTS:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
    }

    void oneTrayAtATime()
    {
        QLockFile second(path());
        {
            QLockFile first(path());
            QVERIFY(claimTray(first));
            QVERIFY(!claimTray(second));
        }
        QVERIFY(claimTray(second));
    }

    void crashedTrayDoesNotCount()
    {
        QCOMPARE(QProcess::execute(QCoreApplication::applicationFilePath(),
                                   {QStringLiteral("--crash-with-lock"), path()}), 7);
        QVERIFY(QFile::exists(path()));
        QLockFile lock(path());
        QVERIFY(claimTray(lock));
    }

    void unwritablePlaceDoesNotStopTheTray()
    {
        QFile blocker(m_dir->filePath(QStringLiteral("not")));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        QLockFile lock(path());
        QVERIFY(claimTray(lock));
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (argc == 3 && qstrcmp(argv[1], "--crash-with-lock") == 0) {
        QLockFile lock(QString::fromLocal8Bit(argv[2]));
        std::_Exit(claimTray(lock) ? 7 : 1);
    }
    TrayLockTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tray-lock.moc"
