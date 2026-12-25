#include "settings.h"
#include "settingtoggle.h"
#include "test-config-home.h"

#include <QAction>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

using namespace Luch;

class SettingToggleTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_config;

    void breakSettingsFile()
    {
        QFile file(Settings::settingsPath());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{broken");
    }

private Q_SLOTS:
    void init()
    {
        m_config = std::make_unique<QTemporaryDir>();
        QVERIFY(!testConfigHome(*m_config).isEmpty());
    }

    void checkMarkFollowsTheStoredValue()
    {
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
        breakSettingsFile();
        action.trigger();
        QVERIFY(!action.isChecked());
        QVERIFY(!settings.logPayload());
        QVERIFY(!settings.errorString().isEmpty());

        QVERIFY(QFile::remove(Settings::settingsPath()));
        action.trigger();
        QVERIFY(action.isChecked());
        QVERIFY(Settings().logPayload());
    }

    // Using one entry also updates one that another process changed.
    void entriesShowWhatAnotherProcessStored()
    {
        Settings settings;
        QAction panel;
        QAction log;
        bindSettingToggle(&panel, &settings, &Settings::showDissection,
                          &Settings::setShowDissection, &Settings::showDissectionChanged);
        bindSettingToggle(&log, &settings, &Settings::logPayload,
                          &Settings::setLogPayload, &Settings::logPayloadChanged);
        Settings().setLogPayload(true);
        panel.trigger();
        QVERIFY(panel.isChecked());
        QVERIFY(log.isChecked());
        QVERIFY(Settings().logPayload());
    }

    void errorIsShownUntilItClears()
    {
        const QString normal = QStringLiteral("normal");
        Settings settings;
        QVERIFY(settings.save());
        QStringList toolTips;
        QStringList warnings;
        auto context = std::make_unique<QObject>();
        bindSettingsError(
            &settings, context.get(), normal,
            [&toolTips](const QString &text) { toolTips << text; },
            [&warnings](const QString &text) { warnings << text; });
        QCOMPARE(toolTips, QStringList{normal});
        QCOMPARE(warnings, QStringList());

        breakSettingsFile();
        settings.setLogPayload(true);
        const QString error = settings.errorString();
        QVERIFY(!error.isEmpty());
        QCOMPARE(toolTips, (QStringList{normal, error}));
        QCOMPARE(warnings, QStringList{error});

        QVERIFY(QFile::remove(Settings::settingsPath()));
        settings.setLogPayload(true);
        QCOMPARE(settings.errorString(), QString());
        QCOMPARE(toolTips, (QStringList{normal, error, normal}));
        QCOMPARE(warnings, QStringList{error});

        context.reset();
        breakSettingsFile();
        settings.setLogPayload(false);
        QVERIFY(!settings.errorString().isEmpty());
        QCOMPARE(toolTips.size(), 3);
        QCOMPARE(warnings.size(), 1);
    }

    void earlierErrorIsShownAtOnce()
    {
        QVERIFY(Settings().save());
        breakSettingsFile();
        Settings settings;
        QVERIFY(!settings.errorString().isEmpty());
        QObject context;
        QStringList toolTips;
        QStringList warnings;
        bindSettingsError(
            &settings, &context, QStringLiteral("normal"),
            [&toolTips](const QString &text) { toolTips << text; },
            [&warnings](const QString &text) { warnings << text; });
        QCOMPARE(toolTips, QStringList{settings.errorString()});
        QCOMPARE(warnings, QStringList{settings.errorString()});
    }
};

QTEST_MAIN(SettingToggleTest)
#include "setting-toggle.moc"
