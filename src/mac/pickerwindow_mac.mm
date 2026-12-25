#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>

#include "pickerwindow_mac.h"
#include "platform.h"

#include <QCursor>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QScreen>

namespace Luch {

QPoint centeredPosition(const QRect &screen, const QSize &window)
{
    return screen.topLeft() + QPoint((screen.width() - window.width()) / 2,
                                     (screen.height() - window.height()) / 2);
}

namespace Platform {

namespace {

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

std::optional<quint64> userInputCount()
{
    // Without a connection to the window server the counters block forever.
    if (QGuiApplication::platformName() != QStringLiteral("cocoa"))
        return std::nullopt;
    quint64 count = 0;
    for (const CGEventType type : {kCGEventLeftMouseDown, kCGEventRightMouseDown,
                                   kCGEventOtherMouseDown, kCGEventKeyDown})
        count += CGEventSourceCounterForEventType(kCGEventSourceStateHIDSystemState, type);
    return count;
}

} // namespace Platform
} // namespace Luch
