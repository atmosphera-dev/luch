#include "centeredwindow.h"
#include "platform.h"

#include <QCursor>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QScreen>
#include <QTemporaryFile>

namespace {

bool checkCalculation()
{
    using Luch::centeredPosition;
    const QRect screen(0, 0, 1024, 768);
    const QRect left(-1920, 200, 1920, 1080);
    return centeredPosition(screen, {500, 300}) == QPoint(262, 234)
        // The same growth above and below leaves the middle where it was.
        && centeredPosition(screen, {500, 600}) == QPoint(262, 84)
        && centeredPosition(left, {500, 300}) == QPoint(-1210, 590);
}

bool isCenteredOn(const QQuickWindow &window, const QScreen *screen)
{
    const QPoint offset = window.geometry().center() - screen->geometry().center();
    if (offset.manhattanLength() <= 1)
        return true;
    qCritical() << window.geometry() << "is not centered on" << screen->geometry();
    return false;
}

// The picker opens on the pointer's screen and stays there while it grows.
bool checkGrowth()
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    if (screens.size() != 2)
        return false;
    QQuickWindow window;
    window.resize(500, 278);
    Luch::Platform::configurePickerWindow(&window);
    QCursor::setPos(screens[1]->geometry().center());
    Luch::Platform::showPickerWindow(&window);
    if (!isCenteredOn(window, screens[1]))
        return false;

    QCursor::setPos(screens[0]->geometry().center());
    for (const QSize &size : {QSize(500, 304), QSize(540, 304), QSize(540, 597), QSize(500, 304)}) {
        window.setWidth(size.width());
        window.setHeight(size.height());
        QCoreApplication::processEvents(); // geometry changes are queued offscreen
        if (window.size() != size || !isCenteredOn(window, screens[1]))
            return false;
    }

    // Taking the focus back leaves it there too.
    Luch::Platform::showPickerWindow(&window);
    return isCenteredOn(window, screens[1]);
}

} // namespace

int main(int argc, char *argv[])
{
    // The scale of the second screen can be given, as 96 times the factor.
    const QByteArray dpi = argc > 1 ? argv[1] : "96";
    QTemporaryFile screens;
    if (!screens.open())
        return 1;
    screens.write(R"({"screens": [
        {"name": "main", "x": 0, "y": 0, "width": 1024, "height": 768},
        {"name": "second", "x": 1024, "y": -100, "width": 1440, "height": 900,
         "logicalDpi": )" + dpi + "}]}");
    screens.close();
    // Qt splits this at every colon, so it gets no path with a drive.
    const QFileInfo file(screens);
    QDir::setCurrent(file.path());
    qputenv("QT_QPA_PLATFORM", "offscreen:configfile=" + file.fileName().toLocal8Bit());

    QGuiApplication app(argc, argv);
    if (!checkCalculation()) {
        qCritical("Wrong centered position");
        return 1;
    }
    return checkGrowth() ? 0 : 1;
}
