#pragma once

class QLocalServer;
class QLocalSocket;

namespace Luch::Platform {

// Before it listens: only this user may connect.
void protectChannel(QLocalServer &server);

// Whether listening fails while another process listens on the same name. If not,
// only the lock tells who owns the channel.
bool channelHasOneServer();

enum class ChannelOwner { ThisUser, SomebodyElse, Gone };
// Who listens on the other end. A link is only for a process of this user.
// That one may then come to the front in place of this process.
ChannelOwner identifyOwner(const QLocalSocket &connection);

} // namespace Luch::Platform
