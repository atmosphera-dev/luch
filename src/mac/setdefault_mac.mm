#import <AppKit/AppKit.h>
#import <dispatch/dispatch.h>

#include "platform.h"
#include "setdefault_mac.h"

#include <QDeadlineTimer>
#include <QDebug>

#include <algorithm>
#include <optional>
#include <utility>

namespace Luch {

namespace {

// The consent dialog waits for a person.
constexpr int consentTimeoutMs = 5 * 60 * 1000;

QString currentHandler(const QString &scheme)
{
    @autoreleasepool {
        NSURL *probe = [NSURL URLWithString:
            (scheme + QStringLiteral("://example.invalid")).toNSString()];
        NSURL *handler = [NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:probe];
        if (!handler)
            return QStringLiteral("(none)");
        NSString *identifier = [NSBundle bundleWithURL:handler].bundleIdentifier;
        return QString::fromNSString(identifier ?: handler.path);
    }
}

const QStringList webSchemes{QStringLiteral("http"), QStringLiteral("https")};

// The bundle that macOS can register, or nil.
NSBundle *luchBundle()
{
    NSBundle *bundle = NSBundle.mainBundle;
    const bool isApp = [bundle.bundleURL.pathExtension isEqualToString:@"app"];
    return isApp && bundle.bundleIdentifier ? bundle : nil;
}

void requestLuch(const QString &scheme, DefaultHandlerCompletion done)
{
    @autoreleasepool {
        [NSWorkspace.sharedWorkspace setDefaultApplicationAtURL:luchBundle().bundleURL
                                           toOpenURLsWithScheme:scheme.toNSString()
                                              completionHandler:^(NSError *failure) {
            done(failure ? QString::fromNSString(failure.localizedDescription) : QString());
        }];
    }
}

// --set-default has only a QCoreApplication, whose event loop does not drain
// the main dispatch queue. The native run loop does.
bool waitOnMainQueue(const std::function<bool()> &done, int timeoutMs)
{
    const QDeadlineTimer deadline(timeoutMs);
    while (!done() && !deadline.hasExpired())
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, deadline.remainingTime() / 1000.0, true);
    return done();
}

} // namespace

std::shared_ptr<DefaultHandlerChange> DefaultHandlerChange::start(
    const QString &self, const QStringList &schemes,
    const DefaultHandlerReader &readHandler,
    const DefaultHandlerRequest &requestChange, const Finished &finished)
{
    const std::shared_ptr<DefaultHandlerChange> change(new DefaultHandlerChange);
    change->m_self = self;
    change->m_schemes = schemes;
    change->m_readHandler = readHandler;
    change->m_requestChange = requestChange;
    change->m_finished = finished;
    change->m_before = change->readHandlers();
    change->askNext();
    return change;
}

void DefaultHandlerChange::askNext()
{
    while (m_current < m_schemes.size() && m_readHandler(m_schemes.at(m_current)) == m_self)
        ++m_current;
    if (m_current == m_schemes.size()) {
        finish();
        return;
    }

    const int request = ++m_requests;
    const auto change = shared_from_this();
    m_requestChange(m_schemes.at(m_current), [change, request](const QString &error) {
        const auto answeredChange = change;
        const QString message = error;
        const int answeredRequest = request;
        dispatch_async(dispatch_get_main_queue(), ^{
            answeredChange->answered(answeredRequest, message);
        });
    });
}

void DefaultHandlerChange::answered(int request, const QString &error)
{
    // An answer can come after giveUp().
    if (!m_finished || request != m_requests)
        return;
    if (error.isEmpty()) {
        ++m_current;
        askNext();
        return;
    }
    m_errors.append(m_schemes.at(m_current) + QStringLiteral(": ") + error);
    finish();
}

void DefaultHandlerChange::giveUp()
{
    if (!m_finished)
        return;
    m_errors.append(m_schemes.at(m_current) + QStringLiteral(": no answer"));
    finish();
}

void DefaultHandlerChange::finish()
{
    DefaultHandlerResult result;
    result.handlers = readHandlers();
    result.registered = result.handlers.count(m_self) == m_schemes.size();
    result.changed = result.handlers != m_before;
    result.errors = m_errors;
    std::exchange(m_finished, {})(result);
}

QStringList DefaultHandlerChange::readHandlers() const
{
    QStringList handlers;
    for (const QString &scheme : m_schemes)
        handlers.append(m_readHandler(scheme));
    return handlers;
}

DefaultHandlerResult registerDefaultHandler(const QString &self,
                                            const QStringList &schemes,
                                            const DefaultHandlerReader &readHandler,
                                            const DefaultHandlerRequest &requestChange,
                                            int timeoutMs)
{
    std::optional<DefaultHandlerResult> result;
    const auto change = DefaultHandlerChange::start(
        self, schemes, readHandler, requestChange,
        [&result](const DefaultHandlerResult &finished) { result = finished; });
    while (!result) {
        const int request = change->requests();
        const auto progress = [&] { return result || change->requests() != request; };
        if (!waitOnMainQueue(progress, timeoutMs))
            change->giveUp();
    }
    return *result;
}

QString defaultHandlerFailure(const DefaultHandlerResult &result)
{
    return result.changed
        ? QStringLiteral("Luch is not the default for both http and https")
        : QStringLiteral("nothing was changed");
}

bool isDefaultBrowser()
{
    @autoreleasepool {
        NSBundle *bundle = luchBundle();
        if (!bundle)
            return false;
        const QString self = QString::fromNSString(bundle.bundleIdentifier);
        return std::all_of(webSchemes.cbegin(), webSchemes.cend(),
                           [&](const QString &scheme) { return currentHandler(scheme) == self; });
    }
}

void requestDefaultBrowser(const std::function<void()> &finished)
{
    @autoreleasepool {
        NSBundle *bundle = luchBundle();
        if (!bundle) {
            finished();
            return;
        }
        DefaultHandlerChange::start(QString::fromNSString(bundle.bundleIdentifier), webSchemes,
                                    currentHandler, requestLuch,
                                    [finished](const DefaultHandlerResult &) { finished(); });
    }
}

QString Platform::defaultHandlerHelp()
{
    return QStringLiteral("Register Luch.app as the default http/https handler, then exit.");
}

int Platform::setDefaultHandler()
{
    @autoreleasepool {
        NSBundle *bundle = luchBundle();
        if (!bundle) {
            qCritical("luch: --set-default works from the Luch.app bundle");
            return 1;
        }

        const DefaultHandlerResult result = registerDefaultHandler(
            QString::fromNSString(bundle.bundleIdentifier), webSchemes,
            currentHandler, requestLuch, consentTimeoutMs);

        for (qsizetype i = 0; i < webSchemes.size(); ++i)
            printf("  %s -> %s\n", qPrintable(webSchemes.at(i)), qPrintable(result.handlers.at(i)));
        if (!result.registered) {
            qCritical().noquote() << "luch:" << defaultHandlerFailure(result);
            for (const QString &error : result.errors)
                qCritical().noquote() << "luch: macOS answered for" << error;
            return 1;
        }

        printf("luch is now the default handler for http and https.\n");
        return 0;
    }
}

} // namespace Luch
