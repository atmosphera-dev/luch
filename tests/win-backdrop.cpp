#include "backdrop.h"
#include "backdrop_win.h"
#include "platform.h"

#include <QWindow>
#include <QtTest>

using namespace Luch;

class WindowsBackdropTest : public QObject
{
    Q_OBJECT

    static QVariantList outline(const QList<QPointF> &points)
    {
        QVariantList list;
        for (const QPointF &point : points)
            list << QVariantMap{{QStringLiteral("x"), point.x()}, {QStringLiteral("y"), point.y()}};
        return list;
    }

    // A panel with a narrower drawer below it.
    const QVariantList m_silhouette = outline({{20, 20}, {120, 20}, {120, 60}, {90, 60},
                                               {90, 90}, {50, 90}, {50, 60}, {20, 60}});

private Q_SLOTS:
    void blurIsNotAvailable() { QVERIFY(!Platform::createBackdrop()->blurAvailable()); }

    void theRegionIsThePanelAndItsEdge()
    {
        const QRegion region = panelRegion(m_silhouette);
        for (const QPoint inside : {QPoint(20, 20), QPoint(119, 59), QPoint(70, 85), QPoint(19, 19)})
            QVERIFY2(region.contains(inside), qPrintable(QDebug::toString(inside)));
        for (const QPoint outside : {QPoint(5, 5), QPoint(17, 40), QPoint(30, 70), QPoint(110, 70),
                                     QPoint(70, 95)})
            QVERIFY2(!region.contains(outside), qPrintable(QDebug::toString(outside)));
        QVERIFY(panelRegion({}).isEmpty());
        QVERIFY(panelRegion(outline({{0, 0}, {9, 9}})).isEmpty());
    }

    void theWindowMayBeLargerThanThePanel() { QVERIFY(Platform::createBackdrop()->trimsWindow()); }

    // The UI sends the outline before the window is known, and again when it grows.
    void theWindowIsLimitedToThePanel()
    {
        QWindow window;
        const auto backdrop = Platform::createBackdrop();
        backdrop->setSilhouette(m_silhouette);
        backdrop->setWindow(&window);
        QCOMPARE(window.mask(), panelRegion(m_silhouette));
        const QVariantList larger = outline({{0, 0}, {300, 0}, {300, 200}, {0, 200}});
        backdrop->setSilhouette(larger);
        QCOMPARE(window.mask(), panelRegion(larger));
    }
};

QTEST_MAIN(WindowsBackdropTest)
#include "win-backdrop.moc"
