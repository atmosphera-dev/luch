#pragma once

#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace Luch {

using DefaultHandlerCompletion = std::function<void(const QString &error)>;
using DefaultHandlerReader = std::function<QString(const QString &scheme)>;
using DefaultHandlerRequest =
    std::function<void(const QString &scheme, DefaultHandlerCompletion)>;

struct DefaultHandlerResult {
    bool registered = false;
    bool changed = false; // at least one scheme has another handler now
    QStringList own;      // the schemes this app handles now
    QStringList handlers; // one per scheme, read back after all requests
    QStringList errors;
};

// Asks macOS for one scheme after the other, without blocking the main thread.
// Stops after the first refused or unanswered request, so a person who says no
// is not asked again. One consent can switch both schemes and make the second
// request fail, so only the handlers read back at the end decide the result.
// A request without an answer within timeoutMs counts as refused.
class DefaultHandlerChange : public std::enable_shared_from_this<DefaultHandlerChange>
{
public:
    using Finished = std::function<void(const DefaultHandlerResult &)>;

    // Call from the main thread; finished is called there, once. macOS may
    // answer a request on any thread. An empty error means success.
    static std::shared_ptr<DefaultHandlerChange> start(
        const QString &self, const QStringList &schemes,
        const DefaultHandlerReader &readHandler,
        const DefaultHandlerRequest &requestChange, int timeoutMs,
        const Finished &finished);

private:
    DefaultHandlerChange() = default;
    void askNext();
    void answered(int request, const QString &error);
    void finish();
    QStringList readHandlers() const;

    QString m_self;
    QStringList m_schemes;
    DefaultHandlerReader m_readHandler;
    DefaultHandlerRequest m_requestChange;
    Finished m_finished;
    int m_timeoutMs = 0;
    QStringList m_before;
    QStringList m_errors;
    qsizetype m_current = 0;
    int m_requests = 0;
};

// The same, waiting for the result.
DefaultHandlerResult registerDefaultHandler(const QString &self,
                                            const QStringList &schemes,
                                            const DefaultHandlerReader &readHandler,
                                            const DefaultHandlerRequest &requestChange,
                                            int timeoutMs);

QString defaultHandlerFailure(const DefaultHandlerResult &result);
// What to tell a user who asked for all schemes and got some of them, or "".
QString partialChangeNote(const QStringList &schemes, const DefaultHandlerResult &result);

// For the running Luch.app.
bool isDefaultBrowser();
void requestDefaultBrowser(const std::function<void(const QString &note)> &finished);

} // namespace Luch
