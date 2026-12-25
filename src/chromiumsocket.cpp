#include "chromiumsocket.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

namespace ChromiumSocket {

namespace {

constexpr const char *kStartToken = "START";
constexpr const char *kAckToken = "ACK";
constexpr const char *kShutdownToken = "SHUTDOWN";
constexpr const char kTokenDelimiter = '\0';
constexpr size_t kMaxAckBytes = 8; // strlen("SHUTDOWN")
// process_singleton_posix.cc kMaxMessageLength. The receiver cuts a longer
// message short and still runs it, with a damaged URL.
constexpr size_t kMaxMessageBytes = 32 * 1024;

// Source values from process_singleton_posix.cc: kRetryAttempts=20 over
// 20 seconds. Luch keeps the same cadence shape but a much smaller
// budget — the CLI floor bounds the total wait.
constexpr int kRetryAttempts = 3;
constexpr auto kSleepInterval = std::chrono::milliseconds(700);

std::string readLink(const std::string &path)
{
    std::string buffer(512, '\0');
    ssize_t len = readlink(path.c_str(), buffer.data(), buffer.size());
    if (len <= 0)
        return {};
    buffer.resize(static_cast<size_t>(len));
    return buffer;
}

bool cookieMatches(const std::string &dir, const std::string &cookie)
{
    return readLink(dir + "/SingletonCookie") == cookie;
}

bool lockFileProcessAlive(const std::string &dir)
{
    const std::string lock = readLink(dir + "/SingletonLock");
    const size_t dash = lock.rfind('-');
    if (dash == std::string::npos)
        return false;
    const long pid = std::strtol(lock.c_str() + dash + 1, nullptr, 10);
    return pid > 0 && kill(pid, 0) == 0;
}

// Bounds connect() too: it waits for as long as a hung browser leaves its
// accept queue full.
bool limitSendWait(int fd, int timeoutMs)
{
    const int bounded = std::max(timeoutMs, 1); // zero would mean forever
    timeval limit{};
    limit.tv_sec = bounded / 1000;
    limit.tv_usec = (bounded % 1000) * 1000;
    return setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit)) == 0;
}

// Mirrors ConnectSocket(): follow the SingletonSocket symlink, verify the
// cookie in the target directory before and after connecting. A
// non-symlink socket is an older Chromium; connect directly.
Attempt attemptDir(const std::string &dir, const std::string &message,
                   int ackTimeoutMs)
{
    const std::string socketLink = dir + "/SingletonSocket";
    const std::string cookieLink = dir + "/SingletonCookie";

    std::string target = readLink(socketLink);
    const bool haveSymlink = !target.empty();
    if (!haveSymlink && errno != EINVAL)
        return {Result::NotRunning};

    std::string connectPath = haveSymlink ? target : socketLink;
    std::string cookie;
    if (haveSymlink) {
        cookie = readLink(cookieLink);
        if (cookie.empty())
            return {Result::Failed};
        const size_t slash = target.rfind('/');
        if (slash == std::string::npos)
            return {Result::Failed};
        const std::string targetDir = target.substr(0, slash);
        if (!cookieMatches(targetDir, cookie))
            return {Result::Failed};
    }

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return {Result::Failed};
    if (!limitSendWait(fd, ackTimeoutMs)) {
        close(fd);
        return {Result::Failed};
    }

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (connectPath.size() >= sizeof(addr.sun_path)) {
        close(fd);
        return {Result::Failed};
    }
    std::strncpy(addr.sun_path, connectPath.c_str(),
                 sizeof(addr.sun_path) - 1);
    if (connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        close(fd);
        return {Result::Failed};
    }

    if (haveSymlink) {
        const size_t slash = connectPath.rfind('/');
        const std::string targetDir =
            slash == std::string::npos ? std::string() : connectPath.substr(0, slash);
        if (!cookieMatches(targetDir, cookie)) {
            close(fd);
            return {Result::Failed};
        }
    }

    if (!sendMessage(fd, message)) {
        close(fd);
        return {Result::Failed, true};
    }
    shutdown(fd, SHUT_WR);
    const std::string reply = receiveReply(fd, ackTimeoutMs);
    close(fd);
    if (reply == kAckToken)
        return {Result::Acked, true};
    if (reply == kShutdownToken)
        return {Result::NotRunning, true};
    return {Result::Failed, true};
}

} // namespace

std::string startMessage(const std::string &cwd,
                         const std::vector<std::string> &argv)
{
    std::string message(kStartToken);
    message.push_back(kTokenDelimiter);
    message.append(cwd);
    for (const std::string &arg : argv) {
        message.push_back(kTokenDelimiter);
        message.append(arg);
    }
    return message;
}

bool sendMessage(int fd, const std::string &message)
{
    size_t sent = 0;
    while (sent < message.size()) {
        // A peer that went away must fail the send, not kill us with SIGPIPE.
        const ssize_t written = send(fd, message.data() + sent,
                                     message.size() - sent, MSG_NOSIGNAL);
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0)
            return false;
        sent += static_cast<size_t>(written);
    }
    return true;
}

std::string receiveReply(int fd, int timeoutMs)
{
    using namespace std::chrono;
    const auto deadline = steady_clock::now() + milliseconds(timeoutMs);
    pollfd pfd{fd, POLLIN, 0};
    int ready = 0;
    do {
        const auto left =
            duration_cast<milliseconds>(deadline - steady_clock::now()).count();
        ready = poll(&pfd, 1, static_cast<int>(std::max<long long>(left, 0)));
    } while (ready < 0 && errno == EINTR);
    if (ready <= 0)
        return {};

    char reply[kMaxAckBytes] = {};
    ssize_t len = 0;
    do {
        len = recv(fd, reply, kMaxAckBytes, 0);
    } while (len < 0 && errno == EINTR);
    return len > 0 ? std::string(reply, static_cast<size_t>(len))
                   : std::string();
}

void sleepBeforeRetry()
{
    std::this_thread::sleep_for(kSleepInterval);
}

// Once sending has begun the browser may already have acted on the message.
bool mayRetry(const Attempt &attempt)
{
    return attempt.result == Result::Failed && !attempt.messageStarted;
}

Result notifyRunningInstance(const std::string &userDataDir,
                             const std::string &cwd,
                             const std::vector<std::string> &argv,
                             int ackTimeoutMs,
                             const std::function<void()> &waitToRetry)
{
    const std::string message = startMessage(cwd, argv);
    if (message.size() > kMaxMessageBytes)
        return Result::Failed;

    struct stat st {};
    const std::string socketLink = userDataDir + "/SingletonSocket";
    if (lstat(socketLink.c_str(), &st) != 0)
        return Result::NotRunning;

    for (int retries = 0;; ++retries) {
        const Attempt attempt = attemptDir(userDataDir, message, ackTimeoutMs);
        if (!mayRetry(attempt))
            return attempt.result;
        if (!lockFileProcessAlive(userDataDir))
            return Result::NotRunning;
        if (retries == kRetryAttempts)
            return Result::Failed;
        waitToRetry();
    }
}

} // namespace ChromiumSocket
