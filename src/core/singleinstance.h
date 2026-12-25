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

    // Returns true if target is ours to open, normally as the new owner of the
    // channel. Returns false once the running owner has it. An owner that does
    // not answer within the limit gets no say: a link twice beats a link lost.
    // The limit covers an owner that is still starting.
    bool tryClaim(const Target &target, int answerLimitMs = 10000);

    // Gives the channel up. Links that were not answered yet stay with their
    // senders, so call this before the process stops taking new ones.
    void leave();

Q_SIGNALS:
    // Connect directly: the sender is told that its link arrived right after.
    void targetArrived(const QString &target);

private:
    bool claimSocket(QLocalSocket &owner);
    void listenOnSocket();

    QLocalServer *m_server = nullptr;
};

} // namespace Luch
