#include "settings.h"
#include "settingtoggle.h"

#include <QAction>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace Luch;

class SettingToggleTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void checkMarkFollowsTheStoredValue()
    {
        QTemporaryDir config;
        QVERIFY(config.isValid());
        QVERIFY(qputenv("XDG_CONFIG_HOME", QFile::encodeName(config.path())));
        Settings settings;
        QAction action;
        bindSettingToggle(&action, &settings, &Settings::logPayload,
                          &Settings::setLogPayload, &Settings::logPayloadChanged);
        QVERIFY(action.isCheckable());
        QVERIFY(!action.isChecked());

        action.trigger();
        QVERIFY(action.isChecked());
        QVERIFY(Settings().logPayload());

        settings.setLogPayload(false);
        QVERIFY(!action.isChecked());

        // A change that cannot be stored must not stay on the menu.
        QFile file(Settings::settingsPath());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{broken");
        file.close();
        action.trigger();
        QVERIFY(!action.isChecked());
        QVERIFY(!settings.logPayload());
        QVERIFY(!settings.errorString().isEmpty());

        QVERIFY(QFile::remove(Settings::settingsPath()));
        action.trigger();
        QVERIFY(action.isChecked());
        QVERIFY(Settings().logPayload());
    }
};

QTEST_MAIN(SettingToggleTest)
#include "setting-toggle.moc"
