#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>

#include "pickerwindow_mac.h"
#include "platform.h"

#include <QCursor>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QScreen>

#include <utility>

#include <unistd.h>

namespace Luch {

QPoint centeredPosition(const QRect &screen, const QSize &window)
{
    return screen.topLeft() + QPoint((screen.width() - window.width()) / 2,
                                     (screen.height() - window.height()) / 2);
}

std::optional<DesktopEvent> classifyPickerInput(bool modifiersChanged, bool commandWasDown,
                                             bool commandIsDown)
{
    if (!modifiersChanged)
        return DesktopEvent::PickerInput;
    if (commandIsDown && !commandWasDown)
        return DesktopEvent::UserLeaving;
    return std::nullopt;
}

namespace Platform {

namespace {

constexpr NSEventMask kMousePresses = NSEventMaskLeftMouseDown
    | NSEventMaskRightMouseDown | NSEventMaskOtherMouseDown;

// The system's own input counters lag the events by up to 600 ms, so they cannot
// tell what caused a focus loss.
class MacDesktopWatch final : public DesktopWatch
{
public:
    explicit MacDesktopWatch(std::function<void(DesktopEvent)> report)
        : m_report(std::move(report))
    {
        // Only events of other apps. macOS asks for a permission for keys, not
        // for the mouse.
        m_elsewhere = [NSEvent addGlobalMonitorForEventsMatchingMask:kMousePresses
            handler:^(NSEvent *) { m_report(DesktopEvent::UserLeaving); }];
        m_inPicker = [NSEvent addLocalMonitorForEventsMatchingMask:kMousePresses
                | NSEventMaskKeyDown | NSEventMaskFlagsChanged
            handler:^NSEvent *(NSEvent *event) {
                const bool command = event.modifierFlags & NSEventModifierFlagCommand;
                const auto input = classifyPickerInput(
                    event.type == NSEventTypeFlagsChanged,
                    std::exchange(m_commandDown, command), command);
                if (input)
                    m_report(*input);
                return event;
            }];
        m_activation = [NSWorkspace.sharedWorkspace.notificationCenter
            addObserverForName:NSWorkspaceDidActivateApplicationNotification
            object:nil queue:nil usingBlock:^(NSNotification *notification) {
                NSRunningApplication *app =
                    notification.userInfo[NSWorkspaceApplicationKey];
                if (app.processIdentifier != getpid())
                    m_report(DesktopEvent::OtherAppActivated);
            }];
    }

    ~MacDesktopWatch() override
    {
        [NSWorkspace.sharedWorkspace.notificationCenter removeObserver:m_activation];
        [NSEvent removeMonitor:m_elsewhere];
        [NSEvent removeMonitor:m_inPicker];
    }

private:
    std::function<void(DesktopEvent)> m_report;
    bool m_commandDown = false;
    id m_elsewhere = nil;
    id m_inPicker = nil;
    id m_activation = nil;
};

void centerOnScreen(QQuickWindow *window)
{
    if (const QScreen *screen = window->screen())
        window->setPosition(centeredPosition(screen->geometry(), window->size()));
}

void centerOnCursorScreen(QQuickWindow *window)
{
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    window->setScreen(screen);
    centerOnScreen(window);
}

void applyOverlayStyle(NSWindow *window)
{
    window.collectionBehavior =
        (window.collectionBehavior & ~(NSWindowCollectionBehaviorFullScreenPrimary
                                       | NSWindowCollectionBehaviorMoveToActiveSpace))
        | NSWindowCollectionBehaviorCanJoinAllSpaces
        | NSWindowCollectionBehaviorFullScreenAuxiliary;
    window.level = NSPopUpMenuWindowLevel;
}

} // namespace

void configurePickerWindow(QQuickWindow *window)
{
    // Qt's regular QNSWindow accepts key and first responder status even
    // when frameless. Qt::Popup would use a QNSPanel that refuses key status.
    window->setFlags(window->flags() | Qt::FramelessWindowHint
                     | Qt::WindowStaysOnTopHint | Qt::CustomizeWindowHint
                     | Qt::NoDropShadowWindowHint);

    // The picker is laid out after it is shown and grows with its details
    // panel. It stays centered, as with layer-shell on Linux.
    const auto recenter = [window] { centerOnScreen(window); };
    QObject::connect(window, &QWindow::widthChanged, window, recenter);
    QObject::connect(window, &QWindow::heightChanged, window, recenter);
}

void showPickerWindow(QQuickWindow *window)
{
    if (!window->isVisible())
        centerOnCursorScreen(window);
    if (QGuiApplication::platformName() != QStringLiteral("cocoa")) {
        window->show();
        return;
    }

    @autoreleasepool {
        auto *view = reinterpret_cast<NSView *>(window->winId());
        applyOverlayStyle(view.window);
        window->show();

        // Showing can update the native window. Do not retain it across
        // shows or assume that Qt's initial ordering also activates the app.
        view = reinterpret_cast<NSView *>(window->winId());
        NSWindow *nativeWindow = view.window;
        applyOverlayStyle(nativeWindow);
        [NSApp activateIgnoringOtherApps:YES];
        [nativeWindow makeKeyAndOrderFront:nil];
        window->requestActivate(); // Cocoa sets QNSView as first responder.
    }
}

std::unique_ptr<DesktopWatch> watchDesktop(std::function<void(DesktopEvent)> report)
{
    if (QGuiApplication::platformName() != QStringLiteral("cocoa"))
        return nullptr;
    return std::make_unique<MacDesktopWatch>(std::move(report));
}

} // namespace Platform
} // namespace Luch
