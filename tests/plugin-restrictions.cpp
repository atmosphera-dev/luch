#include "augmentationpipeline.h"
#include "platform.h"
#include "test-config-home.h"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using namespace Luch;

// Only the plugins this test installs may be found.
QList<Platform::PluginDirectory> Platform::installedPluginDirs()
{
    return {};
}

// What the build gives the test plugins.
QString Platform::pluginSuffix()
{
    return QLatin1Char('.') + QFileInfo(QStringLiteral(VERDICT_LIBRARY)).suffix();
}

// Turning a plugin off must also reach a picker that already loaded it.
class PluginRestrictionsTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    static QVariantMap config(const QString &id, const QVariantMap &entry)
    {
        return {{id, entry}};
    }

    void install(const QString &library, const QString &manifest, const QString &id)
    {
        QVERIFY(QFile::copy(library, m_dir.filePath(id + Platform::pluginSuffix())));
        QVERIFY(QFile::copy(manifest, m_dir.filePath(id + ".json")));
    }

    static QVariantMap target()
    {
        const QString url = QStringLiteral("https://example.test/");
        return {{"kind", "url"}, {"url", url}, {"raw", url}};
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(!testConfigHome(m_dir).isEmpty());
        qputenv("LUCH_PLUGINS_DIR", QFile::encodeName(m_dir.path()));
        qputenv("XDG_DATA_HOME", QFile::encodeName(m_dir.filePath("data")));
        install(VERDICT_LIBRARY, VERDICT_MANIFEST, "verdict-detect");
        install(DELAY_LIBRARY, DELAY_MANIFEST, "delay-unwrap");
    }

    void disabledPluginIsSkippedAtOnce()
    {
        AugmentationPipeline pipeline;
        pipeline.discoverAndLoad();
        QCOMPARE(pipeline.run(target(), 1).value("detected").toList().size(), 1);

        pipeline.setPluginConfigs(config("verdict-detect", {{"enabled", false}}));
        const QVariantMap payload = pipeline.run(target(), 2);
        QVERIFY(payload.value("detected").toList().isEmpty());
        QVERIFY(payload.value("trace").toList().isEmpty());
    }

    void onlinePluginIsSkipped_data()
    {
        QTest::addColumn<QVariantMap>("entry");
        QTest::newRow("disabled") << QVariantMap{{"enabled", false}};
        QTest::newRow("taken offline") << QVariantMap{{"enabled", true}, {"inet", false}};
        QTest::newRow("entry removed") << QVariantMap{};
    }

    void onlinePluginIsSkipped()
    {
        QFETCH(QVariantMap, entry);
        AugmentationPipeline pipeline;
        pipeline.setPluginConfigs(config("delay-unwrap", {{"enabled", true}}));
        pipeline.discoverAndLoad();
        pipeline.run(target(), 1);
        QCOMPARE(pipeline.processingStage(1), QStringLiteral("delay-unwrap"));

        pipeline.setPluginConfigs(config("delay-unwrap", entry));
        const QVariantMap payload = pipeline.run(target(), 2);
        QCOMPARE(pipeline.processingStage(2), QString());
        // The chain still reaches the plugins after it.
        QCOMPARE(payload.value("detected").toList().size(), 1);
    }

    void laterPermissionLoadsNothing()
    {
        AugmentationPipeline pipeline;
        pipeline.discoverAndLoad();
        pipeline.setPluginConfigs(config("delay-unwrap", {{"enabled", true}}));
        pipeline.run(target(), 1);
        QCOMPARE(pipeline.processingStage(1), QString());
    }
};

QTEST_GUILESS_MAIN(PluginRestrictionsTest)
#include "plugin-restrictions.moc"
