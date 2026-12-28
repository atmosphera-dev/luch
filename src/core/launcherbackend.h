#pragma once

#include <QProcessEnvironment>
#include <QString>

#include <functional>

namespace Luch {

struct LaunchRequest;

// Starts what the user chose, in the platform's way.
class LauncherBackend
{
public:
    using Done = std::function<void(bool ok, const QString &error)>;

    virtual ~LauncherBackend() = default;

    // True if exec is an application itself, not a command line.
    virtual bool isApplication(const QString &exec) const;
    // What a launched program inherits.
    virtual QProcessEnvironment childEnvironment() const;

    // Calls done exactly once on the GUI thread, now or later. Not at all if
    // the backend is destroyed first.
    virtual void open(const LaunchRequest &request, const QString &token,
                      Done done) = 0;
    // After Qt was given the text: makes it outlive Luch, as far as the platform
    // can. False if it did not even reach the clipboard.
    virtual bool persistClipboard(const QString &text) = 0;
};

// Starts the request's command, independent of this process and its terminal.
bool startDetached(const LaunchRequest &request);
// The same, reported the way LauncherBackend::open() reports.
void openCommand(const LaunchRequest &request,
                 const LauncherBackend::Done &done);

} // namespace Luch
