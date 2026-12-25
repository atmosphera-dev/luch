#include "browserregistry.h"
#include "config.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

#include <unistd.h>

using namespace Luch;

class BrowserPrecedenceTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_root;
    QString m_case;

    static QByteArray entry(const QByteArray &name, const QByteArray &extra = {})
    {
        return "[Desktop Entry]\nName=" + name + "\nExec=browser %u\n"
               "MimeType=x-scheme-handler/http;\n" + extra;
    }

    QString inCase(const QString &relative) const
    {
        const QString path = m_case + QLatin1Char('/') + relative;
        QDir().mkpath(QFileInfo(path).absolutePath());
        return path;
    }

    void writeFile(const QString &relative, const QByteArray &bytes) const
    {
        QFile file(inCase(relative));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
    }

    static QStringList shown(const BrowserRegistry &registry, int role)
    {
        QStringList values;
        for (int row = 0; row < registry.rowCount(); ++row)
            values << registry.data(registry.index(row), role).toString();
        return values;
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(m_root.isValid());
        m_case = m_root.filePath(
            QStringLiteral("%1-%2").arg(
                QString::fromLatin1(QTest::currentTestFunction()),
                QString::fromLatin1(QTest::currentDataTag())));
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(inCase(QStringLiteral("config"))));
        qputenv("XDG_DATA_HOME", QFile::encodeName(inCase(QStringLiteral("user"))));
        qputenv("XDG_DATA_DIRS",
                QFile::encodeName(inCase(QStringLiteral("system1")) + QLatin1Char(':')
                                  + inCase(QStringLiteral("system2"))));
        writeFile(QStringLiteral("config/luch/config.json"), "{}");
    }

    void firstDirectoryMasksLowerCopies_data()
    {
        QTest::addColumn<QByteArray>("userFile");
        QTest::newRow("hidden") << entry("Mine", "Hidden=true\n");
        QTest::newRow("no display") << entry("Mine", "NoDisplay=true\n");
        QTest::newRow("other MIME type") << entry("Mine", "MimeType=text/plain;\n");
        QTest::newRow("failed TryExec")
            << entry("Mine", "TryExec=/luch-test-no-such-program\n");
        QTest::newRow("empty file") << QByteArray();
    }

    void firstDirectoryMasksLowerCopies()
    {
        QFETCH(QByteArray, userFile);
        writeFile(QStringLiteral("user/applications/browser.desktop"), userFile);
        writeFile(QStringLiteral("system1/applications/browser.desktop"), entry("First"));
        writeFile(QStringLiteral("system2/applications/browser.desktop"), entry("Second"));
        writeFile(QStringLiteral("system2/applications/other.desktop"), entry("Other"));
        Config config;
        const BrowserRegistry registry(&config);
        QCOMPARE(shown(registry, BrowserRegistry::IdRole), QStringList{QStringLiteral("other")});
    }

    void linkMasksLowerCopies_data()
    {
        QTest::addColumn<QString>("target");
        QTest::newRow("dev null") << QStringLiteral("/dev/null");
        QTest::newRow("dangling") << QStringLiteral("/luch-test-no-such-file");
    }

    void linkMasksLowerCopies()
    {
        QFETCH(QString, target);
        QVERIFY(QFile::link(target, inCase(QStringLiteral("user/applications/browser.desktop"))));
        writeFile(QStringLiteral("system1/applications/browser.desktop"), entry("System"));
        Config config;
        QCOMPARE(BrowserRegistry(&config).rowCount(), 0);
    }

    void unreadableFileMasksLowerCopies()
    {
        if (::geteuid() == 0)
            QFAIL("root ignores file permissions; run this test as a normal user");
        const QString relative = QStringLiteral("user/applications/browser.desktop");
        writeFile(relative, entry("Mine"));
        QVERIFY(QFile::setPermissions(inCase(relative), QFileDevice::Permissions{}));
        writeFile(QStringLiteral("system1/applications/browser.desktop"), entry("System"));
        Config config;
        QCOMPARE(BrowserRegistry(&config).rowCount(), 0);
    }

    void nestedFilesUseXdgIds()
    {
        writeFile(QStringLiteral("user/applications/z.desktop"), entry("Zed"));
        writeFile(QStringLiteral("user/applications/a.desktop"), entry("Ace"));
        writeFile(QStringLiteral("user/applications/vendor/browser.desktop"), entry("Nested"));
        writeFile(QStringLiteral("system1/applications/vendor-browser.desktop"), entry("Masked"));
        writeFile(QStringLiteral("system1/applications/deep/er/web.desktop"), entry("Deep"));
        writeFile(QStringLiteral("system2/applications/system.desktop"), entry("System"));
        Config config;
        BrowserRegistry registry(&config);
        QCOMPARE(shown(registry, BrowserRegistry::NameRole),
                 (QStringList{QStringLiteral("Ace"), QStringLiteral("Zed"),
                              QStringLiteral("Nested"), QStringLiteral("Deep"),
                              QStringLiteral("System")}));
        QCOMPARE(shown(registry, BrowserRegistry::IdRole),
                 (QStringList{QStringLiteral("a"), QStringLiteral("z"),
                              QStringLiteral("vendor-browser"), QStringLiteral("deep-er-web"),
                              QStringLiteral("system")}));
        QCOMPARE(shown(registry, BrowserRegistry::ShortcutHintRole),
                 (QStringList{QStringLiteral("A"), QStringLiteral("Z"), QStringLiteral("N"),
                              QStringLiteral("D"), QStringLiteral("S")}));

        registry.setMimeMatches({QStringLiteral("text/plain")});
        QCOMPARE(registry.rowCount(), 0);
        registry.setMimeMatches({QStringLiteral("x-scheme-handler/http")});
        QCOMPARE(registry.rowCount(), 5);
    }

    void manualEntriesOnlyYieldToShownOnes()
    {
        writeFile(QStringLiteral("config/luch/config.json"), R"({"browsers":[
            {"id":"masked","name":"Manual","exec":"manual %u","source":"manual"},
            {"id":"shown","name":"Duplicate","exec":"manual %u","source":"manual"},
            {"id":"off","name":"Off","exec":"manual %u","source":"manual","hidden":true},
            {"id":"hidden-in-config","hidden":true}]})");
        writeFile(QStringLiteral("user/applications/masked.desktop"), entry("Mine", "Hidden=true\n"));
        writeFile(QStringLiteral("system1/applications/masked.desktop"), entry("Masked"));
        writeFile(QStringLiteral("system1/applications/hidden-in-config.desktop"), entry("Hidden"));
        writeFile(QStringLiteral("system1/applications/shown.desktop"), entry("Shown"));
        Config config;
        const BrowserRegistry registry(&config);
        QCOMPARE(shown(registry, BrowserRegistry::NameRole),
                 (QStringList{QStringLiteral("Shown"), QStringLiteral("Manual")}));
        QCOMPARE(registry.execAt(1), QStringLiteral("manual %u"));
    }

    void onlyADesktopEntryDeclaresDbusActivation()
    {
        writeFile(QStringLiteral("config/luch/config.json"), R"({"browsers":[
            {"id":"m","name":"Manual","exec":"browser %u","source":"manual",
             "DBusActivatable":true}]})");
        writeFile(QStringLiteral("user/applications/a.desktop"),
                  entry("Declared", "DBusActivatable=true\n"));
        writeFile(QStringLiteral("user/applications/b.desktop"),
                  entry("Denied", "DBusActivatable=false\n"));
        writeFile(QStringLiteral("user/applications/c.desktop"), entry("Silent"));
        writeFile(QStringLiteral("user/applications/d.desktop"),
                  entry("Elsewhere", "[Desktop Action new]\nDBusActivatable=true\n"));
        // The entry that is shown decides, not the copy it masks.
        writeFile(QStringLiteral("system1/applications/c.desktop"),
                  entry("Masked", "DBusActivatable=true\n"));
        Config config;
        const BrowserRegistry registry(&config);
        QStringList declared;
        for (int row = 0; row < registry.rowCount(); ++row) {
            if (registry.dbusActivatableAt(row))
                declared << registry.idAt(row);
        }
        QCOMPARE(registry.rowCount(), 5);
        QCOMPARE(declared, QStringList{QStringLiteral("a")});
        QVERIFY(!registry.dbusActivatableAt(-1));
        QVERIFY(!registry.dbusActivatableAt(5));
    }
};

QTEST_GUILESS_MAIN(BrowserPrecedenceTest)
#include "browser-precedence.moc"
