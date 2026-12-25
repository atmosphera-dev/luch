#import <AppKit/AppKit.h>

#include "platform.h"

#include <QCursor>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QScreen>

namespace Luch::Platform {

namespace {

void centerOnCursorScreen(QQuickWindow *window)
{
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;
    window->setScreen(screen);
    QRect frame(QPoint(), window->size());
    frame.moveCenter(screen->geometry().center());
    window->setPosition(frame.topLeft());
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
}

void showPickerWindow(QQuickWindow *window)
{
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

} // namespace Luch::Platform
