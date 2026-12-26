#include "centeredwindow.h"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>

namespace Luch {

namespace {

void centerOnScreen(QWindow &window)
{
    if (const QScreen *screen = window.screen())
        window.setPosition(centeredPosition(screen->geometry(), window.size()));
}

} // namespace

QPoint centeredPosition(const QRect &screen, const QSize &window)
{
    return screen.topLeft() + QPoint((screen.width() - window.width()) / 2,
                                     (screen.height() - window.height()) / 2);
}

void centerOnCursorScreen(QWindow &window)
{
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    window.setScreen(screen);
    centerOnScreen(window);
}

void keepCentered(QWindow &window)
{
    const auto recenter = [target = &window] { centerOnScreen(*target); };
    QObject::connect(&window, &QWindow::widthChanged, &window, recenter);
    QObject::connect(&window, &QWindow::heightChanged, &window, recenter);
}

} // namespace Luch
