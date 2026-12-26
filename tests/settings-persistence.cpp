#include "atomicjson.h"
#include "config.h"
#include "file-faults.h"
#include "settings.h"
#include "test-config-home.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <thread>
#include <vector>

using namespace Luch;

class SettingsPersistenceTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_root;
    QString m_configHome;

    QString inConfig(const QString &name) const
    {
        return m_configHome + QStringLiteral("/luch/") + name;
    }

    static void writeFile(const QString &path, const QByteArray &bytes)
    {
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
    }

    static QByteArray readFile(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    static QJsonObject stored()
    {
        return QJsonDocument::fromJson(readFile(Settings::settingsPath())).object();
    }

    static bool storedDissection()
    {
        return stored().value(QStringLiteral("ui")).toObject()
            .value(QStringLiteral("showDissection")).toBool();
    }

    static QStringList filesBeside(const QString &path)
    {
        return QDir(QFileInfo(path).absolutePath())
            .entryList(QDir::Files | QDir::Hidden | QDir::System, QDir::Name);
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(m_root.isValid());
        const QString home = m_root.filePath(
            QStringLiteral("%1-%2").arg(
                QString::fromLatin1(QTest::currentTestFunction()),
                QString::fromLatin1(QTest::currentDataTag())));
        QVERIFY(QDir().mkpath(home));
        m_configHome = testConfigHome(home);
        QVERIFY(!m_configHome.isEmpty());
    }

    void missingFileGivesDefaultsAndSaveStoresThem()
    {
        Settings settings;
        QCOMPARE(Settings::settingsPath(), inConfig(QStringLiteral("settings.json")));
        QVERIFY(!QFile::exists(Settings::settingsPath()));
        QVERIFY(settings.errorString().isEmpty());
        QVERIFY(!settings.showDissection());
        QVERIFY(!settings.logPayload());
        QCOMPARE(settings.maxHops(), 10);

        QVERIFY(settings.save());
        const QJsonObject expected{
            {QStringLiteral("ui"), QJsonObject{{QStringLiteral("showDissection"), false}}},
            {QStringLiteral("maxHops"), 10},
            {QStringLiteral("logPayload"), false},
            {QStringLiteral("plugins"), QJsonObject{}}};
        QCOMPARE(stored(), expected);
        QCOMPARE(filesBeside(Settings::settingsPath()),
                 QStringList{QStringLiteral("settings.json")});
    }

    void togglesReachDiskAndANewInstance()
    {
        Settings settings;
        QList<bool> changes;
        connect(&settings, &Settings::showDissectionChanged, this, [&] {
            // Listeners must already find the change on disk.
            QCOMPARE(storedDissection(), settings.showDissection());
            changes.append(settings.showDissection());
        });
        settings.setShowDissection(true);
        QCOMPARE(changes, QList<bool>{true});
        QVERIFY(Settings().showDissection());
        settings.setShowDissection(false);
        QCOMPARE(changes, (QList<bool>{true, false}));
        QVERIFY(!Settings().showDissection());

        settings.setLogPayload(true);
        settings.setMaxHops(0);
        const Settings reloaded;
        QVERIFY(reloaded.logPayload());
        QCOMPARE(reloaded.maxHops(), 1);
    }

    void unknownKeysSurviveAChange()
    {
        writeFile(Settings::settingsPath(),
                  R"({"future":{"keep":42},"ui":{"futureUi":"keep"},"plugins":{"p":{"custom":7}}})");
        Settings settings;
        settings.setShowDissection(true);
        const QJsonObject expected = QJsonDocument::fromJson(
            R"({"future":{"keep":42},"ui":{"futureUi":"keep","showDissection":true},"plugins":{"p":{"custom":7}}})").object();
        QCOMPARE(stored(), expected);
    }

    void saveLeavesACompleteFileAlone()
    {
        const QByteArray handWritten("{ \"logPayload\":true }");
        writeFile(Settings::settingsPath(), handWritten);
        Settings settings;
        QVERIFY(settings.save());
        settings.setLogPayload(true);
        QCOMPARE(readFile(Settings::settingsPath()), handWritten);
    }

    void legacyPluginFilesAreAdoptedOnSave_data()
    {
        QTest::addColumn<QByteArray>("before");
        QTest::newRow("no settings yet") << QByteArray();
        QTest::newRow("own entry wins")
            << QByteArray(R"({"plugins":{"existing":{"custom":7}}})");
    }

    void legacyPluginFilesAreAdoptedOnSave()
    {
        QFETCH(QByteArray, before);
        if (!before.isEmpty())
            writeFile(Settings::settingsPath(), before);
        writeFile(inConfig(QStringLiteral("plugins/existing.json")), R"({"custom":99})");
        writeFile(inConfig(QStringLiteral("plugins/adopted.json")), R"({"enabled":true})");
        writeFile(inConfig(QStringLiteral("plugins/broken.json")), "{");
        writeFile(inConfig(QStringLiteral("plugins/manifest.json")),
                  R"({"id":"manifest","phase":"clean","inet":false})");
        const int existing = before.isEmpty() ? 99 : 7;

        Settings settings;
        QCOMPARE(settings.pluginConfigs().keys(),
                 (QStringList{QStringLiteral("adopted"), QStringLiteral("existing")}));
        QCOMPARE(readFile(Settings::settingsPath()), before);
        QVERIFY(settings.save());
        const auto plugins = stored().value(QStringLiteral("plugins")).toObject();
        QCOMPARE(plugins.keys(), settings.pluginConfigs().keys());
        QCOMPARE(plugins.value(QStringLiteral("existing")).toObject()
                     .value(QStringLiteral("custom")).toInt(), existing);
    }

    void unusableFileIsReportedAndNeverReplaced_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::newRow("malformed") << QByteArray("{broken");
        QTest::newRow("empty") << QByteArray("");
        QTest::newRow("array") << QByteArray("[]");
        QTest::newRow("ui is not an object") << QByteArray(R"({"ui":true})");
        QTest::newRow("plugins is not an object") << QByteArray(R"({"plugins":[]})");
    }

    void unusableFileIsReportedAndNeverReplaced()
    {
        QFETCH(QByteArray, bytes);
        writeFile(Settings::settingsPath(), bytes);
        Settings settings;
        QVERIFY(settings.errorString().contains(Settings::settingsPath()));
        QSignalSpy dissection(&settings, &Settings::showDissectionChanged);
        settings.setShowDissection(true);
        settings.setLogPayload(true);
        settings.setMaxHops(20);
        QVERIFY(!settings.save());
        QVERIFY(!settings.errorString().isEmpty());
        QVERIFY(!settings.showDissection());
        QVERIFY(!settings.logPayload());
        QCOMPARE(settings.maxHops(), 10);
        QCOMPARE(dissection.count(), 0);
        QCOMPARE(readFile(Settings::settingsPath()), bytes);

        // Repairing the file is enough; no restart is needed.
        writeFile(Settings::settingsPath(), R"({"maxHops":17})");
        settings.setShowDissection(true);
        QVERIFY(settings.errorString().isEmpty());
        QCOMPARE(dissection.count(), 1);
        QCOMPARE(settings.maxHops(), 17);
        QCOMPARE(stored().value(QStringLiteral("maxHops")).toInt(), 17);
        QVERIFY(storedDissection());
    }

    void unreadableFileIsNotTakenForMissing()
    {
        if (const QString why = permissionsDoNotCount(); !why.isEmpty())
            QFAIL(qPrintable(why));
        const QByteArray original(R"({"maxHops":17})");
        writeFile(Settings::settingsPath(), original);
        {
            const UnreadableFile unreadable(Settings::settingsPath());
            QVERIFY(unreadable.isActive());
            Settings settings;
            QVERIFY(!settings.errorString().isEmpty());
            settings.setLogPayload(true);
            QVERIFY(!settings.logPayload());
        }
        QCOMPARE(readFile(Settings::settingsPath()), original);
    }

    void danglingLinkIsNotTakenForMissing()
    {
        QVERIFY(QDir().mkpath(inConfig(QString())));
        const QString absent = inConfig(QStringLiteral("absent.json"));
        QVERIFY(makeSymbolicLink(absent, Settings::settingsPath()));
        Settings settings;
        QVERIFY(!settings.errorString().isEmpty());
        QVERIFY(!settings.save());
        QVERIFY(QFileInfo(Settings::settingsPath()).isSymLink());
        QVERIFY(!QFile::exists(absent));
    }

    void failedWriteKeepsTheValueAndTheFile()
    {
        if (const QString why = permissionsDoNotCount(); !why.isEmpty())
            QFAIL(qPrintable(why));
        Settings settings;
        QVERIFY(settings.save());
        const QByteArray original = readFile(Settings::settingsPath());
        QVERIFY(QFile::setPermissions(Settings::settingsPath(), QFileDevice::ReadOwner));
        QSignalSpy logging(&settings, &Settings::logPayloadChanged);
        settings.setLogPayload(true);
        QVERIFY(!settings.logPayload());
        QCOMPARE(logging.count(), 0);
        QVERIFY(!settings.errorString().isEmpty());
        QCOMPARE(readFile(Settings::settingsPath()), original);

        QVERIFY(QFile::setPermissions(Settings::settingsPath(),
                                      QFileDevice::ReadOwner | QFileDevice::WriteOwner));
        settings.setLogPayload(true);
        QVERIFY(settings.logPayload());
        QCOMPARE(logging.count(), 1);
        QVERIFY(settings.errorString().isEmpty());
    }

    void interleavedInstancesKeepEachOthersChanges()
    {
        Settings first;
        Settings second;
        QSignalSpy secondDissection(&second, &Settings::showDissectionChanged);
        first.setShowDissection(true);
        second.setLogPayload(true);
        QVERIFY(storedDissection());
        QVERIFY(stored().value(QStringLiteral("logPayload")).toBool());
        QVERIFY(second.showDissection());
        QCOMPARE(secondDissection.count(), 1);

        // first still remembers "true"; the request must count anyway.
        second.setShowDissection(false);
        first.setShowDissection(true);
        QVERIFY(storedDissection());
    }

    void aChangeTakesOverPluginEntriesFromDisk()
    {
        writeFile(Settings::settingsPath(), R"({"plugins":{"p":{"enabled":true}}})");
        Settings settings;
        writeFile(Settings::settingsPath(),
                  R"({"plugins":{"p":{"enabled":false,"custom":5}}})");
        settings.setMaxHops(3);
        const QVariantMap plugins{{QStringLiteral("p"),
            QVariantMap{{QStringLiteral("enabled"), false}, {QStringLiteral("custom"), 5}}}};
        QCOMPARE(settings.pluginConfigs(), plugins);
        QCOMPARE(Settings().pluginConfigs(), plugins);
    }

    void lockedFileRejectsTheChange()
    {
        Settings settings;
        QVERIFY(settings.save());
        const QByteArray original = readFile(Settings::settingsPath());
        QLockFile other(Settings::settingsPath() + QStringLiteral(".lock"));
        QVERIFY(other.tryLock());
        settings.setLogPayload(true);
        QVERIFY(!settings.logPayload());
        QVERIFY(!settings.errorString().isEmpty());
        QCOMPARE(readFile(Settings::settingsPath()), original);
        other.unlock();
        settings.setLogPayload(true);
        QVERIFY(settings.logPayload());
    }

    // A full disk, as far as the writers can tell.
    void shortWriteLeavesNothingBehind()
    {
        FullDisk disk(inConfig(QString()));
        QVERIFY2(disk.error().isEmpty(), qPrintable(disk.error()));
        const QString existing = QDir(disk.path()).filePath(QStringLiteral("existing.json"));
        const QString fresh = QDir(disk.path()).filePath(QStringLiteral("fresh.json"));
        const QByteArray original("{\"keep\":true}");
        writeFile(existing, original);
        const QJsonObject large{
            {QStringLiteral("text"), QString(4096, QLatin1Char('x'))}};

        QVERIFY(disk.fill());
        QString writeError;
        QString createError;
        const bool written = writeJsonAtomically(existing, large, writeError);
        const JsonCreate created = createJsonIfAbsent(fresh, large, createError);
        disk.release();

        QVERIFY(!written);
        QVERIFY(!writeError.isEmpty());
        QCOMPARE(created, JsonCreate::Failed);
        QVERIFY(!createError.isEmpty());
        QCOMPARE(readFile(existing), original);
        QCOMPARE(filesBeside(existing), QStringList{QStringLiteral("existing.json")});
    }

#ifdef Q_OS_WIN
    // Qt can use such paths, so our own steps have to as well.
    void aPathMayBeLongerThanWindowsUsuallyAllows()
    {
        const QString path = inConfig(QStringLiteral("%1/%1/%1/new.json")
                                          .arg(QString(90, QLatin1Char('d'))));
        QVERIFY(path.size() > 260);
        QCOMPARE(readJsonObject(path).state, JsonRead::Missing);
        const QJsonObject first{{QStringLiteral("creator"), 1}};
        QString error;
        QCOMPARE(createJsonIfAbsent(path, first, error), JsonCreate::Created);
        QCOMPARE(createJsonIfAbsent(path, {}, error), JsonCreate::AlreadyExists);
        QCOMPARE(readJsonObject(path).document, first);
    }

    // FAT, for example on a USB stick, needs the other way to create a file.
    void aDiskWithoutHardLinksKeepsTheFirstFile()
    {
        const SmallDisk disk;
        QVERIFY2(disk.isMounted(), qPrintable(disk.error()));
        const QString path = disk.path() + QStringLiteral("/new.json");
        const QJsonObject first{{QStringLiteral("creator"), 1}};
        QString error;
        QCOMPARE(createJsonIfAbsent(path, first, error), JsonCreate::Created);
        QCOMPARE(createJsonIfAbsent(path, {{QStringLiteral("creator"), 2}}, error),
                 JsonCreate::AlreadyExists);
        QCOMPARE(readJsonObject(path).document, first);
        QCOMPARE(filesBeside(path), QStringList{QStringLiteral("new.json")});
    }
#endif

    void onlyOneConcurrentCreatorWins()
    {
        const QString path = inConfig(QStringLiteral("race.json"));
        constexpr int count = 16;
        std::vector<JsonCreate> outcomes(count, JsonCreate::Failed);
        std::vector<std::thread> creators;
        for (int i = 0; i < count; ++i) {
            creators.emplace_back([&outcomes, &path, i] {
                QString error;
                outcomes[i] = createJsonIfAbsent(
                    path, {{QStringLiteral("creator"), i}}, error);
            });
        }
        for (std::thread &creator : creators)
            creator.join();

        int winner = -1;
        for (int i = 0; i < count; ++i) {
            if (outcomes[i] == JsonCreate::Created) {
                QCOMPARE(winner, -1);
                winner = i;
            } else {
                QCOMPARE(outcomes[i], JsonCreate::AlreadyExists);
            }
        }
        QVERIFY(winner >= 0);
        QCOMPARE(readJsonObject(path).document.value(QStringLiteral("creator")).toInt(), winner);
        QCOMPARE(filesBeside(path), QStringList{QStringLiteral("race.json")});
    }

    void configDefaultsAreCreatedOnce()
    {
        QVERIFY(Config().focusFollowOnOpen());
        const JsonRead created = readJsonObject(Config::configPath());
        QCOMPARE(created.state, JsonRead::Valid);
        QCOMPARE(created.document.value(QStringLiteral("version")).toInt(), 1);
    }

    void existingConfigIsUsedAndKept()
    {
        const QByteArray own(R"({"focus":{"followOnOpen":false}})");
        writeFile(Config::configPath(), own);
        QVERIFY(!Config().focusFollowOnOpen());
        QCOMPARE(readFile(Config::configPath()), own);
        const JsonRead read = readOrCreateJson(Config::configPath(), {});
        QCOMPARE(read.state, JsonRead::Valid);
        QVERIFY(read.document.contains(QStringLiteral("focus")));
    }

    void reloadTakesOverOutsideChanges()
    {
        writeFile(Settings::settingsPath(),
                  "{\"logPayload\":true,\"plugins\":{\"p\":{\"enabled\":true}}}");
        Settings settings;
        QVERIFY(settings.logPayload());
        QSignalSpy changed(&settings, &Settings::logPayloadChanged);

        writeFile(Settings::settingsPath(),
                  "{\"maxHops\":3,\"plugins\":{\"p\":{\"enabled\":false}}}");
        settings.reload();
        QVERIFY(!settings.logPayload());
        QCOMPARE(changed.size(), 1);
        QCOMPARE(settings.maxHops(), 3);
        QCOMPARE(settings.pluginConfigs().value("p").toMap().value("enabled"),
                 QVariant(false));

        // A broken file means the defaults, not what was allowed before. A
        // legacy file could allow a plugin the broken one turned off.
        writeFile(Settings::settingsPath(),
                  "{\"logPayload\":true,\"plugins\":{\"p\":{\"enabled\":true}}}");
        settings.reload();
        QVERIFY(settings.logPayload());
        writeFile(inConfig("plugins/old.json"), "{\"enabled\":true}");
        writeFile(Settings::settingsPath(), "{broken");
        settings.reload();
        QVERIFY(!settings.errorString().isEmpty());
        QVERIFY(!settings.logPayload());
        QCOMPARE(settings.pluginConfigs(), QVariantMap());

        // What a legacy file turned off stays off, also after a fresh start.
        writeFile(inConfig("plugins/off.json"), "{\"enabled\":false,\"key\":1}");
        const QVariantMap off{{"off", QVariantMap{{"enabled", false}}}};
        settings.reload();
        QCOMPARE(settings.pluginConfigs(), off);
        QCOMPARE(Settings().pluginConfigs(), off);

        writeFile(Settings::settingsPath(), "{\"maxHops\":4}");
        settings.reload();
        QCOMPARE(settings.errorString(), QString());
        QCOMPARE(settings.maxHops(), 4);
    }

    void unusableConfigIsKept()
    {
        writeFile(Config::configPath(), "{broken");
        QVERIFY(Config().focusFollowOnOpen());
        QCOMPARE(readFile(Config::configPath()), QByteArray("{broken"));
    }
};

QTEST_GUILESS_MAIN(SettingsPersistenceTest)
#include "settings-persistence.moc"
