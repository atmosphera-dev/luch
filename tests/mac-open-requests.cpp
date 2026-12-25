#include "openrequests_mac.h"
#include "platform.h"

#include <QDebug>
#include <QFileOpenEvent>
#include <QGuiApplication>
#include <QTimer>

#include <ApplicationServices/ApplicationServices.h>

namespace {

using Luch::LaunchReason;

bool checkLaunchReason()
{
    using Luch::classifyMacLaunch;
    return classifyMacLaunch(false, true, true, false) == LaunchReason::Shell
        && classifyMacLaunch(false, false, false, false) == LaunchReason::Shell
        && classifyMacLaunch(true, true, true, false) == LaunchReason::Finder
        && classifyMacLaunch(true, true, false, false) == LaunchReason::Finder
        && classifyMacLaunch(true, false, true, false) == LaunchReason::Finder
        && classifyMacLaunch(true, false, false, false) == LaunchReason::OpenRequest
        && classifyMacLaunch(true, true, true, true) == LaunchReason::OpenRequest
        && classifyMacLaunch(true, false, true, true) == LaunchReason::OpenRequest;
}

void sendOpenRequest(QGuiApplication &app, const QString &url)
{
    QFileOpenEvent event{QUrl(url)};
    QCoreApplication::sendEvent(&app, &event);
}

bool checkOpenRequests(QGuiApplication &app)
{
    const QString first = QStringLiteral("https://example.test/a%2Fb?q=%25%20%23");
    const QString second = QStringLiteral("file:///Users/user/a%20b%23%25.html");
    const QString forwarded = QStringLiteral("https://example.test/socket");
    const QString later = QStringLiteral("https://example.test/later#c%23");
    auto requests = Luch::Platform::createOpenRequests(app);
    QTimer::singleShot(0, &app, [&] {
        sendOpenRequest(app, first);
        sendOpenRequest(app, second);
    });
    if (requests->waitForFirst() != first)
        return false;

    requests->submit(forwarded);
    QStringList received;
    QObject::connect(requests.get(), &Luch::OpenRequests::targetArrived, &app,
                     [&](const QString &target) {
                         received.append(target);
                         if (target == second)
                             sendOpenRequest(app, later);
                     });
    if (!received.isEmpty())
        return false;
    requests->beginDelivery();
    return received == QStringList{second, forwarded, later};
}

bool checkRelay()
{
    const QString executable = QStringLiteral("/Applications/Luch Test.app/Contents/MacOS/Luch");
    const QString target = QStringLiteral("https://example.test/a%2Fb?q=%25%20%23");
    int calls = 0;
    const bool started = Luch::relayOpenRequest(executable, target,
        [&](const QString &program, const QStringList &arguments) {
            ++calls;
            return program == executable && arguments == QStringList{target};
        });
    const bool failed = Luch::relayOpenRequest(executable, target,
        [](const QString &, const QStringList &) { return false; });
    return started && !failed && calls == 1;
}

void finishLaunching()
{
    CFNotificationCenterPostNotification(
        CFNotificationCenterGetLocalCenter(),
        CFSTR("NSApplicationDidFinishLaunchingNotification"), nullptr, nullptr, true);
}

// What Finder, Spotlight and `open` send to an app that is running already.
bool sendReopenEvent()
{
    const ProcessSerialNumber self{0, kCurrentProcess};
    AEAddressDesc target{typeNull, nullptr};
    AppleEvent event{typeNull, nullptr};
    AppleEvent reply{typeNull, nullptr};
    const bool sent =
        AECreateDesc(typeProcessSerialNumber, &self, sizeof self, &target) == noErr
        && AECreateAppleEvent(kCoreEventClass, kAEReopenApplication, &target,
                              kAutoGenerateReturnID, kAnyTransactionID, &event) == noErr
        && AESendMessage(&event, &reply, kAENoReply, kAEDefaultTimeout) == noErr;
    AEDisposeDesc(&reply);
    AEDisposeDesc(&event);
    AEDisposeDesc(&target);
    return sent;
}

bool checkOpenedAgain(QGuiApplication &app)
{
    int opened = 0;
    for (const bool launchedFirst : {false, true}) {
        const auto requests = Luch::Platform::createOpenRequests(app);
        if (launchedFirst)
            finishLaunching();
        QObject::connect(requests.get(), &Luch::OpenRequests::openedAgain, &app,
                         [&opened] { ++opened; });
        if (!launchedFirst) {
            // AppKit sets its own handler up to this point.
            if (sendReopenEvent())
                return false;
            finishLaunching();
        }
        if (!sendReopenEvent())
            return false;
    }
    // Without a listener the event stays with AppKit.
    const auto unused = Luch::Platform::createOpenRequests(app);
    finishLaunching();
    return opened == 2 && !sendReopenEvent();
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    if (!checkLaunchReason()) {
        qCritical("Incorrect launch reason");
        return 1;
    }
    if (!checkOpenRequests(app)) {
        qCritical("Open requests were lost, reordered or decoded");
        return 1;
    }
    if (!checkOpenedAgain(app)) {
        qCritical("Opening the running app again was not noticed");
        return 1;
    }
    if (!checkRelay()) {
        qCritical("Picker relay did not pass exactly one encoded argument");
        return 1;
    }
    return 0;
}
