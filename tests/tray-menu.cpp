#include "platform.h"
#include "settings.h"
#include "test-config-home.h"
#include "traymenu.h"

#include <QMenuBar>
#include <QSignalSpy>
#include <QSystemTrayIcon>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

using namespace Luch;

class TrayMenuTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_config;

#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    // This program is no app that could be the default browser.
    const QStringList platformEntries{QStringLiteral("Make Luch the default browser"),
                                      QStringLiteral("-")};
    const QString quitText = QStringLiteral("Quit Luch");
#else
    const QStringList platformEntries;
    const QString quitText = QStringLiteral("Quit");
#endif

    static QStringList entries(const QMenu &menu)
    {
        QStringList texts;
        for (const QAction *action : menu.actions())
            texts.append(action->isSeparator() ? QStringLiteral("-") : action->text());
        return texts;
    }

private Q_SLOTS:
    void init()
    {
        m_config = std::make_unique<QTemporaryDir>();
        QVERIFY(!testConfigHome(*m_config).isEmpty());
    }

    void entriesInOrder()
    {
        Settings settings;
        QMenu menu;
        fillTrayMenu(&menu, &settings, [](const QString &) {});
        QCOMPARE(entries(menu), QStringList({QStringLiteral("Always show bottom panel"),
                                             QStringLiteral("Log payload"),
                                             QStringLiteral("-")})
                                    + platformEntries + QStringList{quitText});

        menu.actions().at(0)->trigger();
        QVERIFY(Settings().showDissection());
        QVERIFY(!Settings().logPayload());
        menu.actions().at(1)->trigger();
        QVERIFY(Settings().logPayload());
    }

    // Another process, for example `luch --settings`, may have changed them.
    void showsTheStoredSettingsWhenItOpens()
    {
        Settings settings;
        QMenu menu;
        fillTrayMenu(&menu, &settings, [](const QString &) {});
        QAction *const panel = menu.actions().at(0);
        QAction *const log = menu.actions().at(1);
        QVERIFY(!panel->isChecked());

        Settings().setShowDissection(true);
        Q_EMIT menu.aboutToShow();
        QVERIFY(panel->isChecked());
        QVERIFY(!log->isChecked());
        // The click changes what the menu showed.
        panel->trigger();
        QVERIFY(!panel->isChecked());
        QVERIFY(!Settings().showDissection());
    }

    void onlyALeftClickOpens()
    {
#ifdef Q_OS_WIN
        QVERIFY(Platform::trayClickOpensSettings());
#else
        QVERIFY(!Platform::trayClickOpensSettings());
#endif
        QSystemTrayIcon tray;
        int opened = 0;
        openOnClick(tray, [&opened] { ++opened; });
        Q_EMIT tray.activated(QSystemTrayIcon::Context);
        QCOMPARE(opened, 0);
        Q_EMIT tray.activated(QSystemTrayIcon::Trigger);
        QCOMPARE(opened, 1);
        // The second half of a double click.
        Q_EMIT tray.activated(QSystemTrayIcon::DoubleClick);
        QCOMPARE(opened, 1);
    }

    void quitKeyClosesTheWindowOnly()
    {
        int closed = 0;
        const auto appMenu = Platform::createTrayAppMenu([&closed] { ++closed; });
#ifdef Q_OS_MACOS
        QVERIFY(appMenu);
        QVERIFY(!appMenu->parentWidget());
        QAction *const entry = appMenu->actions().constFirst()->menu()->actions().constFirst();
        QCOMPARE(entry->menuRole(), QAction::QuitRole);
        QCOMPARE(entry->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_Q));
        QSignalSpy aboutToQuit(qApp, &QCoreApplication::aboutToQuit);
        entry->trigger();
        QCOMPARE(closed, 1);
        QCOMPARE(aboutToQuit.count(), 0);
#else
        QVERIFY(!appMenu);
#endif
    }

    void quitEndsTheTray()
    {
        Settings settings;
        QMenu menu;
        fillTrayMenu(&menu, &settings, [](const QString &) {});
        QSignalSpy aboutToQuit(qApp, &QCoreApplication::aboutToQuit);
        QTimer::singleShot(0, menu.actions().constLast(), &QAction::trigger);
        QCOMPARE(QCoreApplication::exec(), 0);
        QCOMPARE(aboutToQuit.count(), 1);
    }
};

QTEST_MAIN(TrayMenuTest)
#include "tray-menu.moc"
