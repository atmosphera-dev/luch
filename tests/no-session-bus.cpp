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
        QVERIFY(!transport.openMozilla(request, QStringLiteral("firefox"),
                                       QStringLiteral("org.mozilla.firefox.L3g_"), {}));
        QVERIFY(!transport.openUri(request, {}));
    }
};

QTEST_GUILESS_MAIN(NoSessionBusTest)
#include "no-session-bus.moc"
