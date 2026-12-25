#include "settings.h"
#include "settingswindow.h"
#include "test-config-home.h"

#include <QGuiApplication>
#include <QTemporaryDir>
#include <QWindow>
#include <QtTest>

using namespace Luch;

class SettingsReopenTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void sameWindowComesBack()
    {
        QTemporaryDir config;
        QVERIFY(!testConfigHome(config).isEmpty());
        Settings settings;
        SettingsWindow settingsWindow(settings, QUrl::fromLocalFile(QStringLiteral(SETTINGS_QML)));
        QVERIFY(QGuiApplication::topLevelWindows().isEmpty());

        QVERIFY(settingsWindow.show());
        QCOMPARE(QGuiApplication::topLevelWindows().size(), 1);
        QWindow *const window = QGuiApplication::topLevelWindows().constFirst();
        QVERIFY(window->isVisible());

        QVERIFY(window->close());
        QVERIFY(!window->isVisible());
        QVERIFY(settingsWindow.show());
        QVERIFY(window->isVisible());

        window->showMinimized();
        QVERIFY(settingsWindow.show());
        QVERIFY(window->isVisible());
        QCOMPARE(window->windowState(), Qt::WindowNoState);
        QCOMPARE(QGuiApplication::topLevelWindows(), QWindowList{window});
    }

    void reportsAMissingInterface()
    {
        QTemporaryDir config;
        QVERIFY(!testConfigHome(config).isEmpty());
        Settings settings;
        SettingsWindow settingsWindow(
            settings, QUrl::fromLocalFile(config.filePath(QStringLiteral("missing.qml"))));
        QVERIFY(!settingsWindow.show());
        QVERIFY(!settingsWindow.show());
    }
};

QTEST_MAIN(SettingsReopenTest)
#include "settings-reopen.moc"
