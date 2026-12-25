#import <AppKit/AppKit.h>
#import <dispatch/dispatch.h>

#include "platform.h"

#include "focustoken.h"
#include "launcherbackend.h"

#include <QFileInfo>
#include <QPointer>
#include <QProcess>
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

    void open(const LaunchCommand &command, Done done) override
    {
        if (isApplication(command.program)) {
            openBundle(command, std::move(done));
            return;
        }

        QProcess process;
        process.setProgram(command.program);
        process.setArguments(command.arguments);
        process.setStandardInputFile(QProcess::nullDevice());
        process.setStandardOutputFile(QProcess::nullDevice());
        process.setStandardErrorFile(QProcess::nullDevice());
        const bool started = process.startDetached();
        done(started, started ? QString() : process.errorString());
    }

    // The native pasteboard retains Qt's plain text after the picker exits.
    void persistClipboard(const QString &) override {}

private:
    void openBundle(const LaunchCommand &command, Done done)
    {
        @autoreleasepool {
            NSURL *url = launchUrl(command.arguments.value(0));
            if (!url.scheme) {
                done(false, QStringLiteral("Invalid URL for browser launch"));
                return;
            }

            NSURL *bundle = [NSURL fileURLWithPath:command.program.toNSString()];
            NSWorkspaceOpenConfiguration *configuration =
                NSWorkspaceOpenConfiguration.configuration;
            configuration.activates = command.activate;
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

class MacFocusTokenRequester final : public FocusTokenRequester
{
public:
    void requestToken(QWindow *, const QString &) override
    {
        QTimer::singleShot(0, this, [this] { Q_EMIT tokenReady({}); });
    }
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
