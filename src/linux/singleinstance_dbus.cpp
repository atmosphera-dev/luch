#include "platform.h"
#include "singleinstance.h"

#include <QDBusConnection>
#include <QDBusMessage>

namespace Luch {

namespace {

const QString kBusName = QStringLiteral("app.luch");
const QString kObjectPath = QStringLiteral("/app/luch");

class DbusEndpoint final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Application")

public:
    explicit DbusEndpoint(SingleInstance *owner)
        : QObject(owner)
        , m_owner(owner)
    {
    }

public Q_SLOTS:
    void Open(const QStringList &uris, const QVariantMap &platformData)
    {
        Q_UNUSED(platformData);
        for (const QString &uri : uris)
            Q_EMIT m_owner->targetArrived(uri);
    }

private:
    SingleInstance *m_owner;
};

bool registerDbus(QDBusConnection &bus, SingleInstance *owner)
{
    if (!bus.registerService(kBusName))
        return false;
    auto endpoint = std::make_unique<DbusEndpoint>(owner);
    if (!bus.registerObject(kObjectPath, endpoint.get(),
                            QDBusConnection::ExportAllSlots)) {
        bus.unregisterService(kBusName);
        return false;
    }
    endpoint.release(); // owned by SingleInstance
    return true;
}

} // namespace

Platform::InstanceClaim Platform::tryClaimSingleInstance(SingleInstance *owner,
                                                         const QString &target)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (registerDbus(bus, owner))
        return InstanceClaim::Claimed;

    // Name taken (or bus failure) — try forwarding to the owner.
    if (bus.isConnected()) {
        QDBusMessage call = QDBusMessage::createMethodCall(
            kBusName, kObjectPath,
            QStringLiteral("org.freedesktop.Application"),
            QStringLiteral("Open"));
        call << QStringList{target} << QVariantMap{};
        const QDBusMessage reply = bus.call(call, QDBus::Block);
        if (reply.type() != QDBusMessage::ErrorMessage)
            return InstanceClaim::Forwarded;
    }
    return InstanceClaim::Unavailable;
}

} // namespace Luch

#include "singleinstance_dbus.moc"
