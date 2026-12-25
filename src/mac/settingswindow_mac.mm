#import <AppKit/AppKit.h>

#include "platform.h"

#include <QGuiApplication>
#include <QQuickWindow>

namespace Luch::Platform {

void activateSettingsWindow(QQuickWindow *window)
{
    if (QGuiApplication::platformName() != QStringLiteral("cocoa"))
        return;

    // Luch may have been running in the background without a Dock icon.
    @autoreleasepool {
        [NSApp activateIgnoringOtherApps:YES];
        auto *view = reinterpret_cast<NSView *>(window->winId());
        [view.window makeKeyAndOrderFront:nil];
        window->requestActivate();
    }
}

} // namespace Luch::Platform
