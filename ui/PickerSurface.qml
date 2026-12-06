import QtQuick
import GlassQml
import "silhouette.js" as Silhouette
import "pickerMaterial.js" as Material

Item {
    id: glass
    required property PickerMetrics metrics

    required property rect face
    property rect topDrawer
    property rect bottomDrawer
    property rect rail
    property rect railOpening
    property var railDividers: []

    readonly property var silhouette: Silhouette.outline(face, topDrawer, bottomDrawer, rail, metrics)
    readonly property var blurRects: Silhouette.blurRects(silhouette)
    readonly property real rimWidth: metrics.length(1)
    readonly property real contactReach: metrics.length(5)
    readonly property color lipLight: Qt.rgba(.94, .94, .94, .18)
    readonly property var material: Material.partition(face, topDrawer, bottomDrawer,
        rail, railOpening, railDividers, width, height, contactReach, rimWidth)

    Glass.adaptiveMode: Glass.Off
    Glass.dropShadow: false
    Glass.blurRadius: 0
    Glass.edgeOpacity: 0

    // The compositor supplies blur; these surfaces don't capture a backdrop.
    GlassSurface {
        id: faceGlass
        anchors.fill: parent
        Glass.tintColor: "#404040"
        Glass.tintOpacity: .12
        maskItem: MaterialCanvas {
            outline: glass.silhouette
            regions: glass.material.face
            pigment: faceGlass.contentColor
        }
    }
    GlassSurface {
        id: railGlass
        anchors.fill: parent
        Glass.tintColor: "#262626"
        Glass.tintOpacity: .18
        maskItem: MaterialCanvas {
            outline: glass.silhouette
            regions: glass.material.rail
            pigment: railGlass.contentColor
        }
    }
    MaterialCanvas {
        anchors.fill: parent
        outline: glass.silhouette
        regions: glass.material.detail
        paintContents: glass.paintDetails
        paintEdge: glass.paintOuterEdge
        pigment: faceGlass.Glass.tint
        railPigment: railGlass.Glass.tint
    }

    component MaterialCanvas: Canvas {
        required property var outline
        required property var regions
        required property color pigment
        property color railPigment: "transparent"
        property var paintContents: null
        property var paintEdge: null

        onOutlineChanged: requestPaint()
        onRegionsChanged: requestPaint()
        onPigmentChanged: requestPaint()
        onRailPigmentChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: drawMaterial()

        function outlinePath(ctx: var): void {
            ctx.beginPath()
            ctx.moveTo(outline[0].x, outline[0].y)
            for (let i = 1; i < outline.length; ++i)
                ctx.lineTo(outline[i].x, outline[i].y)
            ctx.closePath()
        }

        function drawMaterial(): void {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.clearRect(0, 0, width, height)
            outlinePath(ctx)
            ctx.clip()
            ctx.save()
            if (regions.length > 0) {
                ctx.beginPath()
                ctx.fillRule = Qt.WindingFill // detail bands can share pixels
                for (const r of regions)
                    ctx.rect(r.x, r.y, r.width, r.height)
                if (paintContents !== null) {
                    ctx.clip()
                    paintContents(ctx, pigment, railPigment)
                } else {
                    ctx.fillStyle = pigment
                    ctx.fill()
                }
            }
            ctx.restore()
            if (paintEdge !== null) {
                outlinePath(ctx)
                paintEdge(ctx)
            }
        }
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

    function paintFace(ctx: var, tint: color): void {
        const bands = material.faceBands
        for (const r of [bands.topLip, bands.bottomLip]) {
            // Fuse the highlight over its local base, not a GlassSurface.
            ctx.fillStyle = tint
            ctx.fillRect(r.x, r.y, r.width, r.height)
            ctx.fillStyle = lipLight
            ctx.fillRect(r.x, r.y, r.width, r.height)
        }
        const top = bands.top, bottom = bands.bottom
        if (top.height > 0) {
            ctx.fillStyle = lip(ctx, 0, face.y, 0, -top.height, tint, .22)
            ctx.fillRect(top.x, top.y, top.width, top.height)
        }
        if (bottom.height > 0) {
            ctx.fillStyle = lip(ctx, 0, bottom.y, 0, bottom.height, tint, .24)
            ctx.fillRect(bottom.x, bottom.y, bottom.width, bottom.height)
        }
    }

    function paintRail(ctx: var, faceTint: color, railTint: color): void {
        if (rail.height <= 0) return
        const bands = material.railBands, opening = bands.opening
        const edge = face.x, contact = bands.contacts[0].width
        // The divider bands need the rail base only to the left of the
        // contact. The contact or opening supplies the rest underneath.
        ctx.fillStyle = railTint
        for (const d of bands.dividers) {
            for (const r of [d.shadow, d.light]) {
                ctx.fillRect(r.x, r.y, r.width - contact, Math.max(0, Math.min(r.height, opening.y - r.y)))
                const y = Math.max(r.y, opening.y + opening.height)
                ctx.fillRect(r.x, y, r.width - contact, Math.max(0, r.y + r.height - y))
            }
        }
        ctx.fillStyle = lip(ctx, edge, 0, -contact, 0, railTint, .22)
        for (const r of bands.contacts)
            ctx.fillRect(r.x, r.y, r.width, r.height)
        for (const r of bands.lips) {
            ctx.fillStyle = faceTint
            ctx.fillRect(r.x, r.y, r.width, r.height)
            ctx.fillStyle = lipLight
            ctx.fillRect(r.x, r.y, r.width, r.height)
        }
        if (opening.height > 0) {
            const g = ctx.createLinearGradient(opening.x, 0, edge, 0)
            for (const t of [0, .25, .5, .75, 1])
                g.addColorStop(t, mix(railTint, faceTint, t * t * (3 - 2 * t)))
            ctx.fillStyle = g
            ctx.fillRect(opening.x, opening.y, opening.width, opening.height)
        }
        for (const d of bands.dividers) {
            ctx.fillStyle = Qt.rgba(0, 0, 0, .20)
            ctx.fillRect(d.shadow.x, d.shadow.y, d.shadow.width, d.shadow.height)
            ctx.fillStyle = Qt.rgba(.94, .94, .94, .10)
            ctx.fillRect(d.light.x, d.light.y, d.light.width, d.light.height)
        }
    }

    function paintDetails(ctx: var, faceTint: color, railTint: color): void {
        paintFace(ctx, faceTint)
        paintRail(ctx, faceTint, railTint)
    }

    function paintOuterEdge(ctx: var): void {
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
    }
}
