#import <AppKit/AppKit.h>
#import <dispatch/dispatch.h>

#include "platform.h"
#include "setdefault_mac.h"

#include <QDeadlineTimer>
#include <QDebug>

#include <memory>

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

} // namespace

std::optional<QString> waitForDefaultHandler(const DefaultHandlerChange &start,
                                             int timeoutMs)
{
    // Shared with the completion, which can outlive this wait.
    const auto result = std::make_shared<std::optional<QString>>();
    start([result](const QString &error) {
        const QString message = error;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (!result->has_value())
                *result = message;
            CFRunLoopStop(CFRunLoopGetMain());
        });
    });

    // --set-default has only a QCoreApplication, whose event loop does not
    // drain the main dispatch queue. The native run loop does.
    const QDeadlineTimer deadline(timeoutMs);
    while (!result->has_value() && !deadline.hasExpired())
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, deadline.remainingTime() / 1000.0, true);
    return *result;
}

DefaultHandlerResult registerDefaultHandler(const QString &self,
                                            const QStringList &schemes,
                                            const DefaultHandlerReader &readHandler,
                                            const DefaultHandlerRequest &requestChange,
                                            int timeoutMs)
{
    DefaultHandlerResult result;
    QStringList before;
    for (const QString &scheme : schemes)
        before.append(readHandler(scheme));

    for (const QString &scheme : schemes) {
        if (readHandler(scheme) == self)
            continue;
        const auto error = waitForDefaultHandler(
            [&](DefaultHandlerCompletion done) { requestChange(scheme, std::move(done)); },
            timeoutMs);
        if (!error)
            result.errors.append(scheme + QStringLiteral(": no answer"));
        else if (!error->isEmpty())
            result.errors.append(scheme + QStringLiteral(": ") + *error);
        if (!result.errors.isEmpty())
            break;
    }

    result.registered = true;
    for (const QString &scheme : schemes) {
        result.handlers.append(readHandler(scheme));
        result.registered &= result.handlers.last() == self;
    }
    result.changed = result.handlers != before;
    return result;
}

QString defaultHandlerFailure(const DefaultHandlerResult &result)
{
    return result.changed
        ? QStringLiteral("Luch is not the default for both http and https")
        : QStringLiteral("nothing was changed");
}

QString Platform::defaultHandlerHelp()
{
    return QStringLiteral("Register Luch.app as the default http/https handler, then exit.");
}

int Platform::setDefaultHandler()
{
    @autoreleasepool {
        NSBundle *bundle = NSBundle.mainBundle;
        NSURL *bundleUrl = bundle.bundleURL;
        if (![bundleUrl.pathExtension isEqualToString:@"app"] || !bundle.bundleIdentifier) {
            qCritical("luch: --set-default works from the Luch.app bundle");
            return 1;
        }

        const auto requestChange = [bundleUrl](const QString &scheme,
                                               DefaultHandlerCompletion done) {
            [NSWorkspace.sharedWorkspace setDefaultApplicationAtURL:bundleUrl
                                               toOpenURLsWithScheme:scheme.toNSString()
                                                  completionHandler:^(NSError *failure) {
                done(failure ? QString::fromNSString(failure.localizedDescription) : QString());
            }];
        };
        const QStringList schemes{QStringLiteral("http"), QStringLiteral("https")};
        const DefaultHandlerResult result = registerDefaultHandler(
            QString::fromNSString(bundle.bundleIdentifier), schemes,
            currentHandler, requestChange, consentTimeoutMs);

        for (qsizetype i = 0; i < schemes.size(); ++i)
            printf("  %s -> %s\n", qPrintable(schemes.at(i)), qPrintable(result.handlers.at(i)));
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
