#pragma once

#include "openrequests.h"

#include <functional>
#include <memory>

class QLocalServer;

// How a second start of Luch reaches the tray that runs. Its lock says who the
// tray is, and a pipe of its own takes the request.
namespace Luch {

QString trayChannelName();

// For the tray: open is called each time the user starts Luch again, and has to
// show the settings. Ends with the server; null if there is no pipe for it.
std::unique_ptr<QLocalServer> listenAsTray(const std::function<void()> &open);

// For the second start. The tray may still be starting, or be about to end, so
// this tries both to reach it and to take its place, until one works or the time
// is up. A tray that takes the request may bring its window to the front.
RunningTray openRunningTray(const std::function<bool()> &takeItsPlace, int limitMs);

} // namespace Luch
