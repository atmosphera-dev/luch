#import <AppKit/AppKit.h>

#include "openrequests_mac.h"
#include "platform.h"

#include <QEventLoop>
#include <QFileOpenEvent>
#include <QGuiApplication>
#include <QMetaMethod>
#include <QPointer>

#include <unistd.h>

@interface LuchReopenHandler : NSObject {
    Luch::OpenRequests *_requests;
}
- (instancetype)initWithRequests:(Luch::OpenRequests *)requests;
- (void)handleEvent:(NSAppleEventDescriptor *)event reply:(NSAppleEventDescriptor *)reply;
@end

@implementation LuchReopenHandler
- (instancetype)initWithRequests:(Luch::OpenRequests *)requests
{
    if ((self = [super init]))
        _requests = requests;
    return self;
}

- (void)handleEvent:(NSAppleEventDescriptor *)event reply:(NSAppleEventDescriptor *)reply
{
    Q_EMIT _requests->openedAgain();
}
@end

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
        const QPointer<MacOpenRequests> receiver(this);
        m_launchObserver = [NSNotificationCenter.defaultCenter
            addObserverForName:NSApplicationDidFinishLaunchingNotification
            object:nil queue:nil usingBlock:^(NSNotification *notification) {
                if (receiver)
                    receiver->readLaunchNotification(notification);
            }];
    }

    ~MacOpenRequests() override
    {
        if (m_launchObserver)
            [NSNotificationCenter.defaultCenter removeObserver:m_launchObserver];
        if (m_reopenHandler) {
            [NSAppleEventManager.sharedAppleEventManager
                removeEventHandlerForEventClass:kCoreEventClass
                                     andEventID:kAEReopenApplication];
            [m_reopenHandler release];
        }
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

protected:
    void connectNotify(const QMetaMethod &signal) override
    {
        if (signal == QMetaMethod::fromSignal(&OpenRequests::openedAgain)) {
            m_reopenWanted = true;
            handleReopen();
        }
    }

private:
    // Replaces AppKit's own handling, so only where somebody listens. AppKit
    // installs its handler during launch and would replace an earlier one.
    void handleReopen()
    {
        if (!m_reopenWanted || !m_launchFinished || m_reopenHandler)
            return;
        m_reopenHandler = [[LuchReopenHandler alloc] initWithRequests:this];
        [NSAppleEventManager.sharedAppleEventManager
            setEventHandler:m_reopenHandler
                andSelector:@selector(handleEvent:reply:)
              forEventClass:kCoreEventClass
                 andEventID:kAEReopenApplication];
    }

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
        handleReopen();
        if (m_launchLoop)
            m_launchLoop->quit();
    }

    bool m_waitForLaunch;
    bool m_launchFinished = false;
    bool m_defaultLaunch = false;
    bool m_openApplicationEvent = false;
    QEventLoop *m_launchLoop = nullptr;
    id m_launchObserver = nil;
    bool m_reopenWanted = false;
    LuchReopenHandler *m_reopenHandler = nil;
};

} // namespace

void Platform::preAppInit()
{
    launchedByServices = getppid() == 1;
}

bool Platform::startMayBecomeTray()
{
    return launchedByServices;
}

std::unique_ptr<OpenRequests> Platform::createOpenRequests(QCoreApplication &app)
{
    return std::make_unique<MacOpenRequests>(app);
}

} // namespace Luch
