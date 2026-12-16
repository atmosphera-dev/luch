import QtQuick
import "silhouette.js" as Silhouette

Canvas {
    id: glass
    required property PickerMetrics metrics

    required property rect face
    property rect topDrawer
    property rect bottomDrawer
    property rect rail
    property bool blurAvailable: true

    readonly property var silhouette: Silhouette.outline(face, topDrawer, bottomDrawer, rail, metrics)
    readonly property var blurRects: Silhouette.blurRects(silhouette)
    // Neutral smoke. Broad warm light comes from the compositor backdrop.
    readonly property var smokePalette: surfacePalette(blurAvailable)
    readonly property color smoke: smokePalette.smoke
    readonly property color railSmoke: smokePalette.railSmoke
    readonly property real rimWidth: metrics.length(1)
    readonly property real contactReach: metrics.length(5)
    readonly property color lipLight: Qt.rgba(.94, .94, .94, .18)

    onSilhouetteChanged: requestPaint()
    onSmokeChanged: requestPaint()
    onRailSmokeChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    function surfacePalette(blurActive: bool): var {
        if (blurActive) {
            return { smoke: Qt.rgba(64/255, 64/255, 64/255, .40),
                     railSmoke: Qt.rgba(38/255, 38/255, 38/255, .46) }
        }
        return { smoke: Qt.rgba(36/255, 38/255, 42/255, .78),
                 railSmoke: Qt.rgba(36/255, 38/255, 42/255, .72) }
    }

    function path(ctx: var): void {
        ctx.beginPath()
        ctx.moveTo(silhouette[0].x, silhouette[0].y)
        for (let i = 1; i < silhouette.length; ++i)
            ctx.lineTo(silhouette[i].x, silhouette[i].y)
        ctx.closePath()
    }

    // Premultiplied interpolation folds contact shading into the original
    // fill, rather than laying a second translucent pane over it.
    function mix(a: color, b: color, t: real): color {
        const left = a.a * (1 - t), right = b.a * t, alpha = left + right
        return Qt.rgba((a.r * left + b.r * right) / alpha,
                       (a.g * left + b.g * right) / alpha,
                       (a.b * left + b.b * right) / alpha, alpha)
    }

    function lip(ctx: var, x: real, y: real, dx: real, dy: real, tint: color, depth: real): var {
        const g = ctx.createLinearGradient(x, y, x + dx, y + dy)
        const shade = Qt.rgba(0, 0, 0, 1)
        g.addColorStop(0, mix(tint, shade, depth))
        g.addColorStop(.4, mix(tint, shade, depth * .34))
        g.addColorStop(1, tint)
        return g
    }

    function paintFace(ctx: var): void {
        const edge = face.x, span = face.width, bottom = face.y + face.height
        const topContact = Math.min(topDrawer.height, contactReach)
        const bottomContact = Math.min(bottomDrawer.height, contactReach)
        ctx.fillStyle = smoke
        ctx.fillRect(edge, topDrawer.y, span, Math.max(0, topDrawer.height - topContact))
        ctx.fillRect(edge, face.y, span, face.height)
        ctx.fillRect(edge, bottom + bottomContact, span, Math.max(0, bottomDrawer.height - bottomContact))
        if (topContact > 0) {
            ctx.fillStyle = lip(ctx, 0, face.y, 0, -topContact, smoke, .22)
            ctx.fillRect(edge, face.y - topContact, span, topContact)
            ctx.fillStyle = lipLight
            ctx.fillRect(topDrawer.x, face.y, topDrawer.width, rimWidth)
        }
        if (bottomContact > 0) {
            ctx.fillStyle = lip(ctx, 0, bottom, 0, bottomContact, smoke, .24)
            ctx.fillRect(edge, bottom, span, bottomContact)
            ctx.fillStyle = lipLight
            ctx.fillRect(bottomDrawer.x, bottom - rimWidth, bottomDrawer.width, rimWidth)
        }
    }

    function paintRail(ctx: var): void {
        if (rail.height <= 0) return
        const edge = face.x
        const contact = Math.min(rail.width, contactReach)
        // Fill to the canvas edges to include the clipped concave shoulders.
        ctx.fillStyle = railSmoke
        ctx.fillRect(rail.x, 0, rail.width - contact, height)
        ctx.fillStyle = lip(ctx, edge, 0, -contact, 0, railSmoke, .22)
        ctx.fillRect(edge - contact, 0, contact, height)
        ctx.fillStyle = lipLight
        ctx.fillRect(edge, rail.y, rimWidth, rail.height)
    }

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        ctx.clearRect(0, 0, width, height)
        ctx.save()
        path(ctx)
        ctx.clip()
        paintFace(ctx)
        paintRail(ctx)
        // Inner edge and softer outer highlight, both inside the one outline.
        ctx.strokeStyle = Qt.rgba(0, 0, 0, .18)
        ctx.lineWidth = 4 * rimWidth
        ctx.stroke()
        const rim = ctx.createLinearGradient(0, face.y - topDrawer.height,
                                             0, face.y + face.height + bottomDrawer.height)
        rim.addColorStop(0, Qt.rgba(.96, .96, .96, .36))
        rim.addColorStop(.4, Qt.rgba(.96, .96, .96, .28))
        rim.addColorStop(1, Qt.rgba(.96, .96, .96, .19))
        ctx.strokeStyle = rim
        ctx.lineWidth = 2 * rimWidth
        ctx.stroke()
        ctx.restore()
    }
}
