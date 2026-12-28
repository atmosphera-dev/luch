#import <AppKit/AppKit.h>

#include "openrequests_mac.h"
#include "platform.h"

#include <QEventLoop>
#include <QFileOpenEvent>
#include <QGuiApplication>
#include <QMetaMethod>
#include <QPointer>

#include <unistd.h>

#include <utility>

namespace Luch {

LaunchReason classifyMacLaunch(bool launchServices, bool defaultLaunch,
                               bool openApplicationEvent, bool receivedOpenRequest)
{
    if (receivedOpenRequest)
        return LaunchReason::OpenRequest;
    if (!launchServices)
        return LaunchReason::Shell;
    return defaultLaunch || openApplicationEvent ? LaunchReason::AppOpened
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
            AERemoveEventHandler(kCoreEventClass, kAEReopenApplication, m_reopenHandler, false);
            if (m_systemHandler)
                AEInstallEventHandler(kCoreEventClass, kAEReopenApplication,
                                      m_systemHandler, m_systemContext, false);
            DisposeAEEventHandlerUPP(m_reopenHandler);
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
        // Queued: whoever connects may still be setting up.
        if (signal == QMetaMethod::fromSignal(&OpenRequests::openedAgain)
            && std::exchange(m_reopenPending, false))
            QMetaObject::invokeMethod(this, &OpenRequests::openedAgain, Qt::QueuedConnection);
    }

private:
    // Only now: AppKit installs its own handler during launch, and passes on
    // what came earlier after it.
    void watchReopen()
    {
        if (m_reopenHandler)
            return;
        AEGetEventHandler(kCoreEventClass, kAEReopenApplication,
                          &m_systemHandler, &m_systemContext, false);
        m_reopenHandler = NewAEEventHandlerUPP(handleReopen);
        AEInstallEventHandler(kCoreEventClass, kAEReopenApplication,
                              m_reopenHandler, this, false);
    }

    // A listener replaces AppKit's own handling. Without one, AppKit handles
    // the event and the next listener hears of it.
    static OSErr handleReopen(const AppleEvent *event, AppleEvent *reply, SRefCon context)
    {
        auto *self = static_cast<MacOpenRequests *>(context);
        if (self->isSignalConnected(QMetaMethod::fromSignal(&OpenRequests::openedAgain))) {
            Q_EMIT self->openedAgain();
            return noErr;
        }
        self->m_reopenPending = true;
        return self->m_systemHandler
            ? InvokeAEEventHandlerUPP(event, reply, self->m_systemContext, self->m_systemHandler)
            : OSErr(errAEEventNotHandled);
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
        watchReopen();
        if (m_launchLoop)
            m_launchLoop->quit();
    }

    bool m_waitForLaunch;
    bool m_launchFinished = false;
    bool m_defaultLaunch = false;
    bool m_openApplicationEvent = false;
    QEventLoop *m_launchLoop = nullptr;
    id m_launchObserver = nil;
    bool m_reopenPending = false;
    AEEventHandlerUPP m_reopenHandler = nullptr;
    AEEventHandlerUPP m_systemHandler = nullptr;
    SRefCon m_systemContext = nullptr;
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
