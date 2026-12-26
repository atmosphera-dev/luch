#pragma once

#include <QString>

#include <functional>

class QByteArray;
class QLocalServer;
class QLocalSocket;

// How a later start of Luch talks to the one that runs: a line, and an answer
// once it has been taken.
namespace Luch {

enum class Handoff {
    Received,
    Closed,    // the owner went away and did not take the line
    Unanswered // the owner is there but does not react
};

// The limit is for the whole exchange, so a hung owner cannot hold this process.
Handoff handOver(QLocalSocket &owner, const QByteArray &line, int limitMs);

// Passes on each line that a client of the server sends. The client is told
// right after take has returned.
void answerLines(QLocalServer &server, const std::function<void(const QString &line)> &take);

} // namespace Luch
