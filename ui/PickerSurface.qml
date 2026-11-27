import QtQuick
import "silhouette.js" as Silhouette

Canvas {
    id: glass

    required property rect face
    property rect topDrawer
    property rect bottomDrawer
    property rect rail
    property rect railOpening

    readonly property var silhouette: Silhouette.outline(face, topDrawer, bottomDrawer, rail)
    readonly property var blurRects: Silhouette.blurRects(silhouette)
    readonly property color smoke: Qt.rgba(36/255, 38/255, 42/255, .72)
    readonly property color railSmoke: Qt.rgba(36/255, 38/255, 42/255, .5)
    readonly property color rim: Qt.rgba(.93, .94, .94, .24)

    onSilhouetteChanged: requestPaint()
    onRailOpeningChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    function path(ctx: var): void {
        ctx.beginPath()
        ctx.moveTo(silhouette[0].x, silhouette[0].y)
        for (let i = 1; i < silhouette.length; ++i)
            ctx.lineTo(silhouette[i].x, silhouette[i].y)
        ctx.closePath()
    }

    function seam(ctx: var, drawer: rect, at: real, direction: int): void {
        if (drawer.height <= 0) return
        const reach = 5
        const gradient = ctx.createLinearGradient(0, at, 0, at + direction * reach)
        gradient.addColorStop(0, Qt.rgba(0, 0, 0, .23))
        gradient.addColorStop(1, Qt.rgba(0, 0, 0, 0))
        ctx.fillStyle = gradient
        ctx.fillRect(drawer.x, Math.min(at, at + direction * reach), drawer.width, reach)
        ctx.fillStyle = Qt.rgba(.93, .94, .94, .13)
        ctx.fillRect(drawer.x, at - .5, drawer.width, 1)
    }

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        ctx.clearRect(0, 0, width, height)
        ctx.save()
        path(ctx)
        ctx.clip()
        // Adjacent material regions, not translucent layers. The active
        // cell uses the face material and interrupts the rail's seam.
        const edge = face.x, start = railOpening.y
        const end = start + railOpening.height
        ctx.fillStyle = smoke
        ctx.fillRect(edge, 0, width - edge, height)
        if (rail.height > 0) {
            ctx.fillRect(0, start, edge, railOpening.height)
            ctx.fillStyle = railSmoke
            ctx.fillRect(0, 0, edge, start)
            ctx.fillRect(0, end, edge, height - end)
            ctx.fillStyle = rim
            ctx.fillRect(edge - .5, rail.y, 1, Math.max(0, start - rail.y))
            ctx.fillRect(edge - .5, end, 1, Math.max(0, rail.y + rail.height - end))
        }
        seam(ctx, topDrawer, face.y, -1)
        seam(ctx, bottomDrawer, face.y + face.height, 1)
        ctx.restore()
        path(ctx)
        ctx.strokeStyle = rim
        ctx.lineWidth = 1
        ctx.stroke()
    }
}
