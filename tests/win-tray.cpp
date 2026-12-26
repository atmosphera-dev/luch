#include "registration_win.h"
#include "test-config-home.h"
#include "win-registry.h"

#include <QDirIterator>
#include <QMap>
#include <QProcess>
#include <QtTest>

#include <optional>

using namespace Luch;

// The real tray, with folders and a registration of its own.
class WindowsTrayTest : public QObject
{
    Q_OBJECT

    std::optional<TestRegistry> m_registry;
    QString m_config;

    static void start(QProcess &luch, const QStringList &arguments)
    {
        luch.setProcessChannelMode(QProcess::MergedChannels);
        luch.start(QStringLiteral(LUCH_EXECUTABLE), arguments);
    }

    static void stop(QProcess &luch)
    {
        luch.kill();
        QVERIFY(luch.waitForFinished());
    }

    static QString program() { return QStringLiteral(LUCH_EXECUTABLE); }

    bool isRegisteredNow() const { return isRegistered(m_registry->root(), program()); }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("QT_QUICK_BACKEND", "software");
    }

    void init()
    {
        m_registry.emplace();
        m_config = testConfigHome(testProfile.path());
        QVERIFY(!m_config.isEmpty());
    }
    void cleanup() { m_registry.reset(); }

    void theTrayRegistersLuchOnce()
    {
        QProcess first;
        start(first, {QStringLiteral("--daemon")});
        QTRY_VERIFY_WITH_TIMEOUT(isRegisteredNow(), 30000);
        QCOMPARE(first.state(), QProcess::Running);
        stop(first);

        // The next tray finds it right. It repairs only what is missing.
        const QString browser = QStringLiteral("Software\\Clients\\StartMenuInternet\\Luch");
        const QString page = QStringLiteral("Software\\Classes\\LuchHTML");
        QVERIFY(m_registry->setText(page, {}, QStringLiteral("something else")));
        QMap<QString, quint64> written;
        for (const RegistryValue &value : registrationValues(program())) {
            if (value.key != page)
                written.insert(value.key, m_registry->lastWrite(value.key));
        }
        QVERIFY(written.contains(browser));
        QTest::qWait(50);
        QProcess second;
        start(second, {QStringLiteral("--daemon")});
        QTRY_VERIFY_WITH_TIMEOUT(isRegisteredNow(), 30000);
        for (auto key = written.cbegin(); key != written.cend(); ++key)
            QCOMPARE(m_registry->lastWrite(key.key()), key.value());
        stop(second);
    }

    void aLinkDoesNotRegisterLuch()
    {
        QProcess picker;
        start(picker, {QStringLiteral("--report-claim"), QStringLiteral("https://a.test/")});
        QByteArray output;
        QTRY_VERIFY_WITH_TIMEOUT((output += picker.readAll()).contains("claim settled"), 30000);
        QCOMPARE(picker.state(), QProcess::Running);
        stop(picker);

        QProcess inspect;
        start(inspect, {QStringLiteral("--inspect"), QStringLiteral("https://a.test/")});
        QVERIFY(inspect.waitForFinished(30000));
        QCOMPARE(inspect.exitCode(), 0);
        QVERIFY(!m_registry->hasKey(QStringLiteral("Software")));
    }
};

QTEST_GUILESS_MAIN(WindowsTrayTest)
#include "win-tray.moc"
