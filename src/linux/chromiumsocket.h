#pragma once

#include <functional>
#include <string>
#include <vector>

namespace ChromiumSocket {

enum class Result {
    Acked,       // running instance accepted the command
    NotRunning,  // no live SingletonSocket, or the instance is going away
    Failed,      // socket present but handshake unexpected
};

void sleepBeforeRetry();

// Notifies a running Chromium-family instance through its profile
// SingletonSocket, mirroring chrome/browser/process_singleton_posix.cc:
// connect to the symlinked socket (cookie-verified), send
// "START\0<cwd>\0<argv0>\0…" (NUL-framed, no trailing NUL), shutdown the
// write side, expect "ACK" (or "SHUTDOWN" = instance going away).
// The symlink is transiently stale on every Chromium startup, so the
// client retries with the source's sleep interval and verifies the
// lock-file pid is still alive before each retry, the way
// NotifyOtherProcessWithTimeout does. It retries only the connection: once
// the message is on its way the attempt is final, or one launch could open
// several tabs. Any unexpected handshake yields Failed, and callers fall
// back to spawning. So does a message longer than Chromium reads, which is
// never sent.
// It blocks: ackTimeoutMs bounds each connect, send and reply, and the number
// of retries is fixed, so it always returns. Never call it on the GUI thread.
// waitToRetry runs before each retry; tests replace the sleep.
Result notifyRunningInstance(const std::string &userDataDir,
                             const std::string &cwd,
                             const std::vector<std::string> &argv,
                             int ackTimeoutMs,
                             const std::function<void()> &waitToRetry =
                                 sleepBeforeRetry);

// How one attempt ended, and whether it got as far as sending.
struct Attempt {
    Result result = Result::Failed;
    bool messageStarted = false;
};
bool mayRetry(const Attempt &attempt);

// The steps of one exchange on a connected socket. Signals only delay them.
std::string startMessage(const std::string &cwd,
                         const std::vector<std::string> &argv);
bool sendMessage(int fd, const std::string &message);
// Empty when the peer closed or nothing arrived in time.
std::string receiveReply(int fd, int timeoutMs);

} // namespace ChromiumSocket
