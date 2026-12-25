#pragma once

#include <QObject>
#include <QString>

class QLocalServer;
class QLocalSocket;

namespace Luch {

struct Target;

class SingleInstance : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstance(QObject *parent = nullptr);
    ~SingleInstance() override;

    // Returns true if we claimed the channel (owner path). Otherwise
    // forwards target to the running owner and returns false.
    bool tryClaim(const Target &target);

Q_SIGNALS:
    void targetArrived(const QString &target);

private:
    bool claimSocket(QLocalSocket &owner);
    void listenOnSocket();

    QLocalServer *m_server = nullptr;
};

} // namespace Luch
