#include "registration_win.h"
#include "setdefault_win.h"
#include "win-registry.h"

#include <QMap>
#include <QtTest>

#include <optional>

using namespace Luch;

// Only the user can choose the default, so Luch must not claim more than Windows says.
class WindowsSetDefaultTest : public QObject
{
    Q_OBJECT

    std::optional<TestRegistry> m_registry;
    const QString m_program = QStringLiteral("C:/Luch/luch.exe");
    QMap<QString, QString> m_handlers;
    bool m_settingsWork = true;
    int m_settingsOpened = 0;

    DefaultApps apps()
    {
        return {[this](const QString &scheme) { return m_handlers.value(scheme); },
                [this] {
                    ++m_settingsOpened;
                    return m_settingsWork;
                }};
    }

    DefaultRequest request() { return requestDefault(m_registry->root(), m_program, apps()); }
    bool isDefault() { return isDefaultBrowser(m_registry->root(), m_program, apps()); }

private Q_SLOTS:
    void init()
    {
        m_registry.emplace();
        m_handlers.clear();
        m_settingsWork = true;
        m_settingsOpened = 0;
    }
    void cleanup() { m_registry.reset(); }

    void onlyBothSchemesCount_data()
    {
        QTest::addColumn<QString>("http");
        QTest::addColumn<QString>("https");
        QTest::addColumn<bool>("isDefault");
        QTest::newRow("none") << "" << "" << false;
        QTest::newRow("another browser") << "MSEdgeHTM" << "MSEdgeHTM" << false;
        QTest::newRow("http only") << "LuchURL" << "MSEdgeHTM" << false;
        QTest::newRow("https only") << "MSEdgeHTM" << "LuchURL" << false;
        QTest::newRow("our files") << "LuchHTML" << "LuchHTML" << false;
        QTest::newRow("a longer name") << "LuchURL.1" << "LuchURL.1" << false;
        QTest::newRow("both") << "LuchURL" << "LuchURL" << true;
        QTest::newRow("another case") << "luchurl" << "LUCHURL" << true;
    }

    void onlyBothSchemesCount()
    {
        QFETCH(QString, http);
        QFETCH(QString, https);
        QFETCH(bool, isDefault);
        m_handlers = {{QStringLiteral("http"), http}, {QStringLiteral("https"), https}};
        QVERIFY(!this->isDefault()); // not registered yet

        const DefaultRequest done = request();
        QCOMPARE(done.error, QString());
        QCOMPARE(done.handlers, QStringList({http, https}));
        QCOMPARE(done.isDefault, isDefault);
        QCOMPARE(done.settingsOpened, !isDefault);
        QCOMPARE(m_settingsOpened, isDefault ? 0 : 1);
        QCOMPARE(nextStep(done).isEmpty(), isDefault);
        QCOMPARE(this->isDefault(), isDefault);
        QVERIFY(isRegistered(m_registry->root(), m_program));
    }

    void theUserIsToldWhatToDo()
    {
        const DefaultRequest opened = request();
        QVERIFY(nextStep(opened).contains(QStringLiteral("Set default")));
        m_settingsWork = false;
        const DefaultRequest notOpened = request();
        QVERIFY(!notOpened.settingsOpened);
        QVERIFY(nextStep(notOpened).contains(QStringLiteral("open Settings, Apps")));
    }

    void withoutARegistrationThereIsNothingToChoose()
    {
        const QString impossible =
            m_registry->root() + QLatin1Char('\\') + QString(300, QLatin1Char('a'));
        m_handlers = {{QStringLiteral("http"), QStringLiteral("LuchURL")},
                      {QStringLiteral("https"), QStringLiteral("LuchURL")}};
        const DefaultRequest done = requestDefault(impossible, m_program, apps());
        QVERIFY(!done.error.isEmpty());
        QVERIFY(!done.isDefault);
        QCOMPARE(m_settingsOpened, 0);
        QVERIFY(nextStep(done).contains(done.error));
    }

    void theReportOfARemoval()
    {
        QCOMPARE(unregistrationReport({}, false),
                 QStringList{QStringLiteral("Luch was not registered. Nothing was changed.")});

        Unregistration done;
        done.program = QStringLiteral("C:\\Luch\\luch.exe");
        done.removed = QStringList{QStringLiteral("gone")};
        done.kept = QStringList{QStringLiteral("there")};
        const QStringList lines = unregistrationReport(done, false);
        QVERIFY(lines.contains(QStringLiteral("Luch was registered from C:\\Luch\\luch.exe")));
        QVERIFY(lines.indexOf(QStringLiteral("  gone")) < lines.indexOf(QStringLiteral("  there")));
        const QStringList asDefault = unregistrationReport(done, true);
        QCOMPARE(asDefault.size(), lines.size() + 1);
        QVERIFY(asDefault.join(QLatin1Char(' ')).contains(QStringLiteral("choose another app")));
    }

    // The real question to Windows. This program changes no answer.
    void windowsNamesItsHandlers()
    {
        const DefaultApps windows = windowsDefaultApps();
        qInfo("http is opened by \"%s\"", qPrintable(windows.handler(QStringLiteral("http"))));
        QVERIFY(!windows.handler(QStringLiteral("http")).isEmpty());
        QCOMPARE(windows.handler(QStringLiteral("luch-test-nobody")), QString());
    }
};

QTEST_GUILESS_MAIN(WindowsSetDefaultTest)
#include "win-set-default.moc"
