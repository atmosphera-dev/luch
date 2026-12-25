#import <AppKit/AppKit.h>

#include "openrequests_mac.h"
#include "platform.h"

#include <QEventLoop>
#include <QFileOpenEvent>
#include <QGuiApplication>
#include <QPointer>

#include <unistd.h>

namespace Luch {

LaunchReason classifyMacLaunch(bool launchServices, bool defaultLaunch,
                               bool openApplicationEvent, bool receivedOpenRequest)
{
    if (receivedOpenRequest)
        return LaunchReason::OpenRequest;
    if (!launchServices)
        return LaunchReason::Shell;
    return defaultLaunch || openApplicationEvent ? LaunchReason::Finder
                                                 : LaunchReason::OpenRequest;
}

namespace {

// Launch Services launches GUI bundles through launchd. Capture the original
// parent before startup in case a shell or detached picker forwarder exits.
bool launchedByServices = false;

bool isOpenApplicationEvent(NSAppleEventDescriptor *event)
{
    return event.eventClass == kCoreEventClass && event.eventID == kAEOpenApplication;
}

class MacOpenRequests final : public OpenRequests
{
public:
    explicit MacOpenRequests(QCoreApplication &app)
        : m_waitForLaunch(launchedByServices
                          && QGuiApplication::platformName() == QStringLiteral("cocoa"))
    {
        app.installEventFilter(this);
        if (!m_waitForLaunch)
            return;
        const QPointer<MacOpenRequests> receiver(this);
        m_launchObserver = [NSNotificationCenter.defaultCenter
            addObserverForName:NSApplicationDidFinishLaunchingNotification
            object:NSApp queue:nil usingBlock:^(NSNotification *notification) {
                if (receiver)
                    receiver->readLaunchNotification(notification);
            }];
    }

    ~MacOpenRequests() override
    {
        if (m_launchObserver)
            [NSNotificationCenter.defaultCenter removeObserver:m_launchObserver];
    }

    LaunchReason launchReason() override
    {
        if (m_waitForLaunch && !m_launchFinished && !hasPending()) {
            QEventLoop waiting;
            m_launchLoop = &waiting;
            connect(this, &OpenRequests::requestBuffered, &waiting, &QEventLoop::quit);
            waiting.exec();
            m_launchLoop = nullptr;
        }
        return classifyMacLaunch(m_waitForLaunch, m_defaultLaunch,
                                 m_openApplicationEvent, hasPending());
    }

private:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() != QEvent::FileOpen)
            return OpenRequests::eventFilter(watched, event);

        // Qt Cocoa emits one QFileOpenEvent per input, including when the
        // AppKit openFiles callback contains a list.
        const auto *openEvent = static_cast<QFileOpenEvent *>(event);
        submit(openEvent->url().toString(QUrl::FullyEncoded));
        return true;
    }

    void readLaunchNotification(NSNotification *notification)
    {
        NSNumber *flag = notification.userInfo[NSApplicationLaunchIsDefaultLaunchKey];
        m_defaultLaunch = flag.boolValue;
        m_openApplicationEvent = isOpenApplicationEvent(
            NSAppleEventManager.sharedAppleEventManager.currentAppleEvent);
        m_launchFinished = true;
        if (m_launchLoop)
            m_launchLoop->quit();
    }

    bool m_waitForLaunch;
    bool m_launchFinished = false;
    bool m_defaultLaunch = false;
    bool m_openApplicationEvent = false;
    QEventLoop *m_launchLoop = nullptr;
    id m_launchObserver = nil;
};

} // namespace

void Platform::preAppInit()
{
    launchedByServices = getppid() == 1;
}

std::unique_ptr<OpenRequests> Platform::createOpenRequests(QCoreApplication &app)
{
    return std::make_unique<MacOpenRequests>(app);
}

} // namespace Luch
