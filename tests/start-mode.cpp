#include "startmode.h"

#include <QtTest>

using namespace Luch;

class StartModeTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void followsTheLaunchReason()
    {
        QCOMPARE(startMode(LaunchReason::Shell), StartMode::Help);
        QCOMPARE(startMode(LaunchReason::AppOpened), StartMode::Tray);
        QCOMPARE(startMode(LaunchReason::OpenRequest), StartMode::Picker);
    }
};

QTEST_GUILESS_MAIN(StartModeTest)
#include "start-mode.moc"
