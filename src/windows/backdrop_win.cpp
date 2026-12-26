#include "backdrop_win.h"

#include "backdrop.h"
#include "platform.h"

#include <QPointer>
#include <QPolygon>
#include <QVariantMap>
#include <QWindow>

namespace Luch {

QRegion panelRegion(const QVariantList &silhouette)
{
    if (silhouette.size() < 3)
        return {};
    QPolygonF outline;
    for (const QVariant &point : silhouette) {
        const QVariantMap coordinates = point.toMap();
        outline.append(QPointF(coordinates.value(QStringLiteral("x")).toReal(),
                               coordinates.value(QStringLiteral("y")).toReal()));
    }
    const QRegion panel(outline.toPolygon(), Qt::WindingFill);
    QRegion wider = panel;
    for (const int x : {-1, 0, 1}) {
        for (const int y : {-1, 0, 1})
            wider += panel.translated(x, y);
    }
    return wider;
}

namespace {

// Nothing behind the picker is blurred, so the UI draws its solid version.
class SolidBackdrop final : public Backdrop
{
public:
    bool blurAvailable() const override { return false; }
    bool trimsWindow() const override { return true; }

    void setWindow(QWindow *window) override
    {
        m_window = window;
        applyPanel();
    }

    void setBlurRects(const QVariantList &) override {}

    void setSilhouette(const QVariantList &points) override
    {
        m_panel = panelRegion(points);
        applyPanel();
    }

private:
    // Without it the transparent part of the window would take the clicks that
    // are meant for what is seen through it.
    void applyPanel()
    {
        if (m_window)
            m_window->setMask(m_panel);
    }

    QPointer<QWindow> m_window;
    QRegion m_panel;
};

} // namespace

std::unique_ptr<Backdrop> Platform::createBackdrop()
{
    return std::make_unique<SolidBackdrop>();
}

} // namespace Luch
