#include "settings.h"
#include "test-config-home.h"
#include "traymenu.h"

#include <QMenu>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

using namespace Luch;

class TrayMenuTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_config;

#ifdef Q_OS_MACOS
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
        fillTrayMenu(&menu, &settings);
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

    void quitEndsTheTray()
    {
        Settings settings;
        QMenu menu;
        fillTrayMenu(&menu, &settings);
        QSignalSpy aboutToQuit(qApp, &QCoreApplication::aboutToQuit);
        QTimer::singleShot(0, menu.actions().constLast(), &QAction::trigger);
        QCOMPARE(QCoreApplication::exec(), 0);
        QCOMPARE(aboutToQuit.count(), 1);
    }
};

QTEST_MAIN(TrayMenuTest)
#include "tray-menu.moc"
