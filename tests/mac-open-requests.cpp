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

// Links that come together go to one picker, in order.
bool checkRelay(QGuiApplication &app)
{
    const QString executable = QStringLiteral("/Applications/Luch Test.app/Contents/MacOS/Luch");
    const QStringList together{QStringLiteral("https://example.test/a%2Fb?q=%25%20%23"),
                               QStringLiteral("file:///Users/user/a%20b%23%25.html"),
                               QStringLiteral("https://example.test/third")};
    const QString later = QStringLiteral("https://example.test/later");
    auto requests = Luch::Platform::createOpenRequests(app);
    QObject context;
    QList<QStringList> started;
    bool rightProgram = true;
    Luch::relayOpenRequests(*requests, context, executable,
        [&](const QString &program, const QStringList &arguments) {
            rightProgram = rightProgram && program == executable;
            started.append(arguments);
            return started.size() > 1; // a failed start does not stop the next one
        });
    sendOpenRequest(app, together.first()); // before delivery starts
    requests->beginDelivery();
    sendOpenRequest(app, together.at(1));
    sendOpenRequest(app, together.at(2));
    QCoreApplication::processEvents();
    sendOpenRequest(app, later);
    QCoreApplication::processEvents();
    return rightProgram && started == QList<QStringList>{together, {later}};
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

// Stands in for AppKit's own handler, which the offscreen platform lacks.
OSErr countEvent(const AppleEvent *, AppleEvent *, SRefCon count)
{
    ++*static_cast<int *>(count);
    return noErr;
}

bool checkOpenedAgain(QGuiApplication &app)
{
    int system = 0;
    int opened = 0;
    const AEEventHandlerUPP counter = NewAEEventHandlerUPP(countEvent);
    AEInstallEventHandler(kCoreEventClass, kAEReopenApplication, counter, &system, false);
    const auto listen = [&](Luch::OpenRequests &requests) {
        QObject::connect(&requests, &Luch::OpenRequests::openedAgain, &app,
                         [&opened] { ++opened; });
    };
    {
        const auto requests = Luch::Platform::createOpenRequests(app);
        finishLaunching();
        // Until somebody listens the event stays with the system too.
        if (!sendReopenEvent() || !sendReopenEvent() || system != 2)
            return false;
        listen(*requests);
        QCoreApplication::processEvents();
        if (opened != 1) // several early ones count once
            return false;
        if (!sendReopenEvent() || opened != 2 || system != 2)
            return false;
    }
    {
        const auto requests = Luch::Platform::createOpenRequests(app);
        listen(*requests);
        finishLaunching();
        QCoreApplication::processEvents();
        if (opened != 2 || !sendReopenEvent() || opened != 3 || system != 2)
            return false;
    }
    // The system has its handler back.
    const bool restored = sendReopenEvent() && opened == 3 && system == 3;
    AERemoveEventHandler(kCoreEventClass, kAEReopenApplication, counter, false);
    DisposeAEEventHandlerUPP(counter);
    return restored;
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
    if (!checkRelay(app)) {
        qCritical("Links opened together did not start one picker");
        return 1;
    }
    return 0;
}
