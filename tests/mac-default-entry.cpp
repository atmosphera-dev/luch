#include "defaultbrowserentry_mac.h"

#include <QMenu>
#include <QtTest>

using namespace Luch;

class DefaultEntryTest : public QObject
{
    Q_OBJECT

    const QString make = QStringLiteral("Make Luch the default browser");
    const QString done = QStringLiteral("Luch is the default browser");

private Q_SLOTS:
    void textAndState()
    {
        QCOMPARE(defaultBrowserEntry(false, false).text, make);
        QVERIFY(defaultBrowserEntry(false, false).enabled);
        QCOMPARE(defaultBrowserEntry(false, true).text, make);
        QVERIFY(!defaultBrowserEntry(false, true).enabled);
        for (const bool asking : {false, true}) {
            QCOMPARE(defaultBrowserEntry(true, asking).text, done);
            QVERIFY(!defaultBrowserEntry(true, asking).enabled);
        }
    }

    void followsTheRequestAndTheSystem()
    {
        bool isDefault = false;
        QList<std::function<void()>> requests;
        QMenu menu;
        addDefaultBrowserEntry(&menu, [&] { return isDefault; },
                               [&](const std::function<void()> &finished) { requests.append(finished); });
        QAction *const entry = menu.actions().constFirst();
        QCOMPARE(entry->text(), make);

        // One request at a time, also when the menu opens again meanwhile.
        entry->trigger();
        QVERIFY(!entry->isEnabled());
        Q_EMIT menu.aboutToShow();
        QVERIFY(!entry->isEnabled());
        entry->trigger();
        QCOMPARE(requests.size(), 1);

        // Refused: available again.
        requests.at(0)();
        QCOMPARE(entry->text(), make);
        QVERIFY(entry->isEnabled());

        entry->trigger();
        QCOMPARE(requests.size(), 2);
        isDefault = true;
        requests.at(1)();
        QCOMPARE(entry->text(), done);
        QVERIFY(!entry->isEnabled());

        // Changed in System Settings: seen when the menu opens.
        isDefault = false;
        Q_EMIT menu.aboutToShow();
        QCOMPARE(entry->text(), make);
        QVERIFY(entry->isEnabled());
    }

    void answerAfterTheMenuIsGone()
    {
        std::function<void()> finished;
        {
            QMenu menu;
            addDefaultBrowserEntry(&menu, [] { return false; },
                                   [&](const std::function<void()> &done) { finished = done; });
            menu.actions().constFirst()->trigger();
        }
        finished();
    }
};

QTEST_MAIN(DefaultEntryTest)
#include "mac-default-entry.moc"
