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
// Whether a later start still counts with an earlier one: not if that had more than
// leadMs before it, and so all the time it needs.
bool isAwaited(const ProcessStart &earlier, const ProcessStart &later, int leadMs);

// Waits until each Luch of this session that was started before this process has
// left the order or ended, the first one first. One that takes longer than the limit
// is not waited for any more, by nobody. False if there was one.
bool awaitEarlierStarts(int limitMs, int leadMs);

} // namespace Luch
