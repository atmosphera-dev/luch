#include "dbustransport.h"
#include "launchrequest.h"

#include <QDBusConnection>
#include <QtTest>

// CTest points DBUS_SESSION_BUS_ADDRESS at nothing.
class NoSessionBusTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void transportsDecline()
    {
        QVERIFY(!QDBusConnection::sessionBus().isConnected());
        Luch::LaunchRequest request;
        request.program = QStringLiteral("firefox");
        request.selectedUrl = QStringLiteral("https://selected.example/");
        request.arguments = {request.selectedUrl};
        request.desktopId = QStringLiteral("org.gnome.Epiphany");
        Luch::DbusTransport transport;
        QStringList answers;
        const auto record = [&answers](const char *call) {
            return [&answers, call](bool accepted) {
                answers << QLatin1String(call)
                        + QLatin1String(accepted ? " accepted" : " declined");
            };
        };
        transport.openMozilla(request, QStringLiteral("firefox"),
                              QStringLiteral("org.mozilla.firefox.L3g_"), {},
                              record("mozilla"));
        transport.openUri(request, {}, record("uri"));
        QCOMPARE(answers, QStringList{});
        QCoreApplication::processEvents();
        QCOMPARE(answers, (QStringList{"mozilla declined", "uri declined"}));
    }
};

QTEST_GUILESS_MAIN(NoSessionBusTest)
#include "no-session-bus.moc"
