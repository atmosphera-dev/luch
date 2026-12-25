#import <AppKit/AppKit.h>
#import <dispatch/dispatch.h>

#include "platform.h"

#include "focustoken.h"
#include "launcherbackend.h"
#include "launchrequest.h"

#include <QFileInfo>
#include <QPointer>
#include <QTimer>

#include <utility>

namespace Luch::Platform {

namespace {

NSURL *launchUrl(const QString &target)
{
    const QFileInfo file(target);
    if (file.isAbsolute())
        return [NSURL fileURLWithPath:file.absoluteFilePath().toNSString()];
    NSURL *url = [NSURL URLWithString:target.toNSString()];
    if (url.scheme)
        return url;
    return file.isFile() ? [NSURL fileURLWithPath:file.absoluteFilePath().toNSString()]
                         : nil;
}

class MacLauncherBackend final : public LauncherBackend
{
public:
    bool isApplication(const QString &exec) const override
    {
        const QFileInfo info(exec);
        return info.isAbsolute() && info.isDir()
            && info.suffix().compare(QStringLiteral("app"), Qt::CaseInsensitive) == 0;
    }

    void open(const LaunchRequest &request, const QString &token,
              Done done) override
    {
        Q_UNUSED(token); // macOS has no activation tokens
        if (request.application)
            openBundle(request, std::move(done));
        else
            openCommand(request, done);
    }

    // The native pasteboard retains Qt's plain text after the picker exits.
    void persistClipboard(const QString &) override {}

private:
    void openBundle(const LaunchRequest &request, Done done)
    {
        @autoreleasepool {
            NSURL *url = launchUrl(request.selectedUrl);
            if (!url.scheme) {
                done(false, QStringLiteral("Invalid URL for browser launch"));
                return;
            }

            NSURL *bundle = [NSURL fileURLWithPath:request.program.toNSString()];
            NSWorkspaceOpenConfiguration *configuration =
                NSWorkspaceOpenConfiguration.configuration;
            configuration.activates = request.activate;
            const QPointer<QObject> context(&m_completionContext);
            [NSWorkspace.sharedWorkspace openURLs:@[url]
                withApplicationAtURL:bundle configuration:configuration
                completionHandler:^(NSRunningApplication *app, NSError *error) {
                    const bool opened = app && !error;
                    const QString message = error
                        ? QString::fromNSString(error.localizedDescription)
                        : QStringLiteral("Launch Services did not open the browser");
                    // NSWorkspace may complete off the GUI thread. The block
                    // owns its copies, and checks lifetime only on the GUI thread.
                    dispatch_async(dispatch_get_main_queue(), ^{
                        if (context)
                            done(opened, opened ? QString() : message);
                    });
                }];
        }
    }

    QObject m_completionContext;
};

// macOS needs no token, so every request is answered with an empty one.
class MacFocusTokenRequester final : public FocusTokenRequester
{
public:
    void requestToken(quint64 serial, QWindow *, const QString &) override
    {
        m_pending = serial;
        QTimer::singleShot(0, this, [this, serial] {
            if (m_pending != serial)
                return;
            m_pending = 0;
            Q_EMIT tokenReady(serial, {});
        });
    }
    void cancel() override { m_pending = 0; }

private:
    quint64 m_pending = 0; // 0 when nothing is pending
};

} // namespace

std::unique_ptr<FocusTokenRequester> createFocusTokenRequester()
{
    return std::make_unique<MacFocusTokenRequester>();
}

std::unique_ptr<LauncherBackend> createLauncherBackend()
{
    return std::make_unique<MacLauncherBackend>();
}

} // namespace Luch::Platform
