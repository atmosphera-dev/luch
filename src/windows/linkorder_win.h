#pragma once

#include <QtTypes>

// Windows starts one process for each link. Those of links that are opened together
// are not ready in the order in which they were started.
namespace Luch {

struct ProcessStart {
    quint32 id = 0;
    quint64 time = 0; // when Windows started it
};
bool startedBefore(const ProcessStart &a, const ProcessStart &b);

// Waits until each Luch of this session that was started before this process has
// left the order or ended. The limit is for all of them together. False if it is up.
bool awaitEarlierStarts(int limitMs);

} // namespace Luch
