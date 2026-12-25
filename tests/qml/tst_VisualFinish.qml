import QtQuick
import QtTest
import "../../ui" as UI
import "../../ui/silhouette.js" as Silhouette

TestCase {
    id: fixture
    name: "VisualFinish"
    width: 640
    height: 480
    visible: true
    when: windowShown
    property int laneHeight: 100
    UI.PickerMetrics { id: testMetrics }

    FontLoader { id: labelFont; source: "../../assets/fonts/Luch.ttf" }
    FontLoader { source: "../../assets/fonts/Inter-Regular.ttf" }
    FontLoader { source: "../../assets/fonts/JetBrainsMono-Regular.ttf" }
    FontMetrics { id: anatomyFont; font.family: "JetBrains Mono"; font.pixelSize: testMetrics.px(11) }

    Item {
        id: stage
        anchors.fill: parent

        Rectangle { anchors.fill: parent; color: "white" }
        Item { id: faceItem; anchors.centerIn: parent; width: 400; height: 150 }

        UI.PickerSurface {
            id: glass
            metrics: testMetrics
            anchors.fill: parent
            face: Qt.rect(120, 165, faceItem.width, faceItem.height)
            rail: Qt.rect(pills.x, pills.y, pills.width, pills.height)
            topDrawer: Qt.rect(162, 113, 316, 52)
            bottomDrawer: Qt.rect(162, 315, 316, 148)
        }

        UI.VariantPills {
            id: pills
            metrics: testMetrics
            anchors.right: faceItem.left
            anchors.verticalCenter: faceItem.verticalCenter
            spineHeight: fixture.laneHeight
        }
    }

    Component { id: lightsComponent; UI.LightsStrip { width: implicitWidth; height: implicitHeight; metrics: testMetrics } }
    Component {
        id: browserComponent
        UI.BrowserDelegate {
            metrics: testMetrics
            width: metrics.browserCellWidth
            height: metrics.browserCellHeight
            name: "Firefox"
            iconName: ""
            shortcutHint: "F"
            selected: false
            accent: "#7fc8ff"
            textStrong: "white"
            textFaint: "gray"
        }
    }
    Component {
        id: anatomyComponent
        UI.DissectionPanel {
            width: implicitWidth
            height: implicitHeight
            metrics: testMetrics
            expanded: false
            presentedUrl: "https://example.test/shop?item=42#details"
            domainParser: QtObject {
                function eTLDPlusOne(host) { return host }
                function normalizeDomain(host) { return host }
            }
        }
    }

    function makeVariants(n) {
        return Array.from({ length: n }, (_, i) => ({ url: "https://v" + i + ".example/", label: "version " + i }))
    }
    function init() {
        laneHeight = 100
        pills.variants = makeVariants(2)
        pills.selection = 0
        glass.blurAvailable = true
    }
    function test_font_loads_as_luch_labels() {
        tryCompare(labelFont, "status", FontLoader.Ready)
        compare(labelFont.name, "Luch Labels")
    }
    function test_browser_card_fill() {
        const tile = createTemporaryObject(browserComponent, stage)
        verify(tile)
        compare(tile.cardFill(false, false), "transparent")
        compare(tile.cardFill(false, true), Qt.rgba(1, 1, 1, .04))
        compare(tile.cardFill(true, false), Qt.rgba(1, 1, 1, .08))
        compare(tile.cardFill(true, true), Qt.rgba(1, 1, 1, .08))
    }
    function test_browser_selection_encloses_centered_content() {
        const tile = createTemporaryObject(browserComponent, stage, { x: 20, y: 20 })
        verify(tile)
        const frame = findChild(tile, "browser-selection-frame")
        verify(frame)
        const content = tile.children.find(item => item instanceof Column)
        const [icon, name, mnemonic] = content.children
        compare(frame.border.width, 0)
        compare(frame.color, Qt.rgba(0, 0, 0, 0))
        mouseMove(stage, 0, 0)
        mouseMove(tile, tile.width / 2, tile.height / 2)
        tryCompare(frame, "color", Qt.rgba(1, 1, 1, .04))
        compare(frame.border.width, 0)

        tile.selected = true
        compare(frame.color, Qt.rgba(1, 1, 1, .08))
        compare(frame.border.width, testMetrics.px(1.5))
        compare(frame.border.color, tile.accent)
        compare(frame.mapToItem(tile, 0, 0), Qt.point(0, 0))
        compare([frame.width, frame.height], [tile.width, tile.height])
        compare(icon.border.width, testMetrics.px(1))
        compare(icon.border.color, Qt.rgba(242 / 255, 244 / 255, 246 / 255, .2))
        compare(mnemonic.font.weight, Font.Bold)
        compare(mnemonic.color, tile.textStrong)

        const minimumPadding = testMetrics.px(6)
        const stroke = frame.border.width
        for (const item of [icon, name, mnemonic]) {
            const { x, y } = item.mapToItem(frame, 0, 0)
            const right = frame.width - x - item.width
            const bottom = frame.height - y - item.height
            const gap = Math.min(x, y, right, bottom)
            // The spacing token is measured to the card's bounds.
            verify(gap >= minimumPadding && gap > stroke,
                   `Card padding for ${item}: left ${x}, top ${y}, right ${right}, bottom ${bottom}, stroke ${stroke}`)
            fuzzyCompare(x, right, 1)
        }
        const top = icon.mapToItem(frame, 0, 0).y
        const bottom = frame.height - mnemonic.mapToItem(frame, 0, mnemonic.height).y
        fuzzyCompare(top, bottom, 1)
    }
    function test_original_only_hides_spine() {
        pills.variants = makeVariants(1)
        compare(pills.height, 0)
        compare(pills.visible, false)
        compare(pills.x + pills.width, faceItem.x)
    }
    function test_counts_and_bounds() {
        for (const n of [2, 6, 7, 8, 9, 10, 29]) {
            pills.variants = makeVariants(n)
            compare(pills.height, laneHeight)
            verify(pills.visible && pills.width > 0)
            compare(pills.x + pills.width, faceItem.x)
            compare(pills.y + pills.height / 2, faceItem.y + faceItem.height / 2)
        }
    }
    function test_width_stable_across_counts() {
        const firstWidth = pills.width
        compare(firstWidth, 34)
        for (const n of [7, 10, 29, 99]) {
            pills.variants = makeVariants(n)
            compare(pills.width, firstWidth)
        }
        pills.variants = makeVariants(110)
        verify(pills.width > firstWidth)
    }
    function test_digit_size_stable() {
        const size = pills.digitSize
        pills.variants = makeVariants(110)
        compare(pills.digitSize, size)
        compare(size, 12)
    }
    function test_density_preserves_padding() {
        pills.variants = makeVariants(6)
        const cellHeight = pills.cellHeight
        pills.variants = makeVariants(20)
        compare(pills.cellHeight, cellHeight)
        compare(pills.height, laneHeight)
        verify(cellHeight >= pills.digitSize + testMetrics.px(8))
    }
    function test_text_centered_in_visible_area() {
        // Inspect the real rendered delegate and typography, not a copy.
        pills.variants = makeVariants(3)
        const view = pills.children.find(item => item instanceof ListView)
        tryVerify(() => view.itemAtIndex(0) !== null)
        const cell = view.itemAtIndex(0)
        const label = cell.children.find(item => item instanceof Text)
        compare(label.text, "0")
        compare(label.font.family, "JetBrains Mono")
        compare(cell.mapToItem(pills, 0, 0).y, pills.padV)
        compare(view.itemAtIndex(1).y - cell.y, pills.cellHeight + view.spacing)
        tryVerify(() => Math.abs(label.x + label.width / 2 - cell.width / 2) <= .5)
        tryVerify(() => Math.abs(label.y + label.height / 2 - cell.height / 2) <= .5)
        verify(label.x >= pills.chipPadH - .5)
    }
    function test_panel_move_tracks_structurally() {
        faceItem.anchors.horizontalCenterOffset = 30
        compare(pills.x + pills.width, faceItem.x)
        faceItem.anchors.horizontalCenterOffset = 0
    }
    function test_lane_change_reflows() {
        pills.variants = makeVariants(24)
        laneHeight = 60
        compare(pills.height, 60)
        pills.selection = 19
        const view = pills.children.find(item => item instanceof ListView)
        tryVerify(() => {
            const selected = view.itemAtIndex(19)
            if (!selected)
                return false
            const top = selected.mapToItem(view, 0, 0).y
            return top >= 0 && top + selected.height <= view.height
        })
    }
    function test_selection_moves_chip_without_moving_spine() {
        pills.variants = makeVariants(3)
        const view = pills.children.find(item => item instanceof ListView)
        tryVerify(() => view.itemAtIndex(2) !== null)
        const first = view.itemAtIndex(0)
        const third = view.itemAtIndex(2)
        const firstChip = first.children.find(item => item instanceof Rectangle)
        const thirdChip = third.children.find(item => item instanceof Rectangle)
        compare(firstChip.color, Qt.rgba(1, 1, 1, .16))
        compare(thirdChip.color, Qt.rgba(0, 0, 0, 0))
        const geometry = [pills.x, pills.y, pills.width, pills.height]
        pills.selection = 2
        compare([pills.x, pills.y, pills.width, pills.height], geometry)
        compare(firstChip.color, Qt.rgba(0, 0, 0, 0))
        compare(thirdChip.color, Qt.rgba(1, 1, 1, .16))
        compare(third.Accessible.checked, true)
        compare(first.Accessible.checked, false)
    }
    function test_surface_palette() {
        const blur = glass.surfacePalette(true)
        compare(blur.smoke, Qt.rgba(64/255, 64/255, 64/255, .40))
        compare(blur.railSmoke, Qt.rgba(38/255, 38/255, 38/255, .46))
        const fallback = glass.surfacePalette(false)
        compare(fallback.smoke, Qt.rgba(36/255, 38/255, 42/255, .78))
        compare(fallback.railSmoke, Qt.rgba(36/255, 38/255, 42/255, .72))
    }
    function test_rendered_blur_availability_toggle() {
        const x = glass.face.x + 50, y = glass.face.y + 33
        const railX = glass.face.x - 10, railY = glass.rail.y + 64
        const bounds = glass.blurRects
        tryVerify(() => Math.abs(grabImage(glass).red(x, y) - 179) <= 2)
        fuzzyCompare(grabImage(glass).red(railX, railY), 155, 2)

        glass.blurAvailable = false
        tryVerify(() => Math.abs(grabImage(glass).red(x, y) - 84) <= 2)
        const fallback = grabImage(glass)
        fuzzyCompare(fallback.green(x, y), 86, 2)
        fuzzyCompare(fallback.blue(x, y), 89, 2)
        fuzzyCompare(fallback.red(railX, railY), 97, 2)
        fuzzyCompare(fallback.red(x, glass.topDrawer.y + 10), 84, 2)
        fuzzyCompare(fallback.red(x, glass.bottomDrawer.y + 10), 84, 2)
        compare(glass.blurRects, bounds)

        glass.blurAvailable = true
        tryVerify(() => Math.abs(grabImage(glass).red(x, y) - 179) <= 2)
        fuzzyCompare(grabImage(glass).red(railX, railY), 155, 2)
    }
    function test_rendered_material_has_no_stacked_tint_at_join() {
        pills.variants = makeVariants(3)
        const x = glass.face.x, y = glass.rail.y + 16
        const clearRail = glass.rail.y + glass.rail.height - 19
        tryVerify(() => Math.abs(grabImage(glass).red(x - 10, clearRail) - 155) <= 2)
        const frame = grabImage(glass)
        // grabImage samples the opaque window. Check tint composited on white.
        fuzzyCompare(frame.red(x + 12, y), 179, 2)
        verify(frame.red(x - 1, y) < 155)
        verify(frame.red(x, y) > 179)
        fuzzyCompare(frame.red(x - 10, clearRail), 155, 2)
        compare(frame.red(x - 1, y + 22), frame.red(x - 1, y))
        compare(frame.red(x, y + 22), frame.red(x, y))
        verify(frame.red(x + 60, glass.face.y - 1) < 179) // crown contact
        verify(frame.red(x + 60, glass.bottomDrawer.y) < 179)
        compare(frame.red(x + 30, glass.topDrawer.y - 4), 255) // outside silhouette
        const bounds = glass.blurRects
        pills.selection = 1
        compare(grabImage(glass).red(x - 1, y), frame.red(x - 1, y))
        compare(grabImage(glass).red(x - 1, y + 22), frame.red(x - 1, y + 22))
        compare(glass.blurRects, bounds)
    }
    function test_rendered_outer_edge_has_clipped_band_and_gradient() {
        const x = glass.topDrawer.x + 38
        const top = glass.topDrawer.y
        const bottom = glass.bottomDrawer.y + glass.bottomDrawer.height - 1
        const frame = grabImage(glass)
        // Straight stretches of the same drawer tint, on the white fixture.
        compare(frame.red(x, top - 1), 255)
        compare(frame.red(x, bottom + 1), 255)
        fuzzyCompare(frame.red(x, top + 1), 147, 9)
        fuzzyCompare(frame.red(x, bottom - 1), 147, 9)
        verify(frame.red(x, top) > frame.red(x, bottom) + 4)
        verify(frame.red(x, bottom) > frame.red(x, bottom - 1) + 3)
        fuzzyCompare(frame.red(x, top + 3), 179, 2)
        fuzzyCompare(frame.red(x, bottom - 3), 179, 2)
    }
    function test_blur_rects_track_add_remove() {
        function at(x, y) {
            return glass.blurRects.some(r => x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height)
        }
        const x = pills.x + 4
        const center = pills.y + pills.height / 2
        verify(at(x, center))
        verify(!at(pills.x, pills.y)) // rounded spine corner
        verify(!at(x, pills.y + pills.height + 7))
        pills.variants = makeVariants(1)
        verify(!at(x, center))
        verify(!at(120, 165)) // main top-left corner stays outside
        verify(!at(162, 113)) // drawer top-left corner stays outside
        verify(at(210, 130) && at(210, 330))
        const outline = glass.silhouette
        for (const r of glass.blurRects) {
            verify(Number.isInteger(r.x) && Number.isInteger(r.y)
                && Number.isInteger(r.width) && Number.isInteger(r.height))
            verify(r.width > 0 && r.height > 0)
            for (let y = r.y + .25; y < r.y + r.height; y += .5) {
                const span = Silhouette.spanAt(outline, y)
                verify(r.x >= span[0] && r.x + r.width <= span[1])
            }
        }
    }
    function test_lights_production_only() {
        const strip = createTemporaryObject(lightsComponent, fixture, {
            roster: [{ id: "plugin", title: "Clean URLs", loaded: true },
                     { id: "unloaded", title: "Unloaded", loaded: false }]
        })
        verify(strip)
        compare(strip.chain.length, 1)
        compare(strip.stateFor("plugin"), "dim")
        strip.processing = "plugin"
        compare(strip.stateFor("plugin"), "shimmer")
        strip.trace = [{ plugin: "plugin", data: { url: "https://resolved.test/" } }]
        compare(strip.stateFor("plugin"), "shimmer")
        strip.processing = ""
        compare(strip.stateFor("plugin"), "amber")
        compare(strip.effectiveGlow("shimmer", 0.25), 0.25)
        compare(strip.effectiveGlow("amber", 0.1), 1.0)
        strip.trace = [{ plugin: "plugin", data: { verdict: "dangerous", url: "https://evil.test/" } }]
        strip.processing = "plugin"
        compare(strip.stateFor("plugin"), "red")
        compare(strip.effectiveGlow("red", 0.0), 1.0)
    }
    function test_crown_columns_and_rendered_reflow() {
        const strip = createTemporaryObject(lightsComponent, fixture, { maximumWidth: 260 })
        compare([0, 1, 2, 3, 4, 6].map(count => strip.crownColumns(count)), [1, 1, 2, 3, 3, 3])
        const grid = strip.children.find(item => item instanceof Grid)
        for (const n of [2, 3, 6]) {
            strip.roster = Array.from({ length: n }, (_, i) => ({
                id: "p" + i, title: i === 0 ? "Clean URLs" : "Long plugin title " + i, loaded: true
            }))
            tryCompare(grid, "columns", Math.min(3, n))
            const clusters = grid.children.filter(item => item instanceof Row)
            tryVerify(() => clusters[1].x > clusters[0].x)
            compare(clusters.length, n)
            compare(clusters[0].y, clusters[1].y)
            if (n === 6) {
                tryVerify(() => clusters[3].y > clusters[0].y)
                compare(clusters[5].y, clusters[3].y)
            }
            const label = clusters[0].children.find(item => item instanceof Text)
            const lamp = clusters[0].children[0]
            compare(label.text, "Clean URLs")
            compare(label.font.family, "Inter")
            compare(label.font.pixelSize, 12)
            compare(lamp.width, 10)
            compare(label.x - lamp.x - lamp.width, 8)
            fuzzyCompare(lamp.y + lamp.height / 2, label.y + label.height / 2, .5)
            tryVerify(() => strip.implicitWidth <= strip.maximumWidth, 5000,
                "crown width " + strip.implicitWidth + " exceeds " + strip.maximumWidth)
        }
    }
    function test_anatomy_label_column_and_alignment() {
        const panel = createTemporaryObject(anatomyComponent, fixture, { expanded: true, width: 310 })
        compare(panel.computeLabelCol([], anatomyFont, 22), 22)
        const wideLabel = "localized fragment label"
        compare(panel.computeLabelCol([{ label: wideLabel }, { label: "host" }], anatomyFont, 22),
            Math.ceil(anatomyFont.advanceWidth(wideLabel)))
        const expected = Math.max(panel.minLabelCol, Math.ceil(anatomyFont.advanceWidth("fragment")))
        compare(panel.labelCol, expected)
        const column = findChild(panel, "anatomy-rows")
        const rows = column.children.filter(item => item instanceof Row)
        compare(rows.length, 7)
        for (const row of rows) {
            const [key, value] = row.children
            compare(key.mapToItem(panel, 0, 0).x, 0)
            compare(key.horizontalAlignment, Text.AlignRight)
            compare(value.horizontalAlignment, Text.AlignLeft)
            compare(value.mapToItem(panel, 0, 0).x, expected + panel.rowGap)
        }
        panel.width += 100
        compare(panel.labelCol, expected)
    }

    function test_anatomy_handle_palette() {
        const panel = createTemporaryObject(anatomyComponent, stage)
        verify(panel)
        compare(panel.handleFill(false, false), Qt.rgba(0, 0, 0, 0))
        compare(panel.handleFill(false, true), Qt.rgba(1, 1, 1, .10))
        compare(panel.handleFill(true, false), Qt.rgba(1, 1, 1, .05))
        compare(panel.handleFill(true, true), Qt.rgba(1, 1, 1, .05))
        compare(panel.chevronColor(false, false), "#a3a6ab")
        compare(panel.chevronColor(false, true), "#f2f4f6")
        compare(panel.chevronColor(true, false), "#f2f4f6")
        compare(panel.chevronColor(true, true), "#f2f4f6")
    }

    function test_anatomy_pull_geometry_and_click() {
        const panel = createTemporaryObject(anatomyComponent, stage, { x: 20, y: 20, width: 334 })
        verify(panel)
        const handle = findChild(panel, "anatomy-handle")
        const capsule = findChild(handle, "anatomy-handle-capsule")
        const chevron = findChild(handle, "anatomy-handle-chevron")
        const rows = findChild(panel, "anatomy-rows")
        verify(handle && capsule && chevron && rows)
        compare(handle.width, panel.width)
        compare(handle.height, 24)
        compare([capsule.width, capsule.height, capsule.radius], [40, 24, 12])
        compare(chevron.width, 22)
        fuzzyCompare(chevron.height, 6, .1)
        const gaps = [chevron.x, capsule.width - chevron.x - chevron.width,
                      chevron.y, capsule.height - chevron.y - chevron.height]
        for (const gap of gaps)
            fuzzyCompare(gap, 9, .1)
        compare(chevron.rotation, 0)
        for (const child of [handle, capsule, chevron])
            verify(!child.children.some(item => item instanceof Text))
        tryCompare(panel, "height", 24)
        verify(!rows.visible)
        compare(handle.mapToItem(panel, 0, 0).y, 0)
        compare(handle.Accessible.role, Accessible.Button)
        compare(handle.Accessible.name, "Show URL details")
        compare(handle.Accessible.checkable, true)
        compare(handle.Accessible.checked, false)

        let requests = 0
        panel.toggleRequested.connect(function applyToggle() {
            requests++
            panel.expanded = !panel.expanded
        })

        const edgeX = 12
        verify(edgeX < capsule.x)
        mouseMove(handle, edgeX, handle.height / 2)
        tryCompare(capsule, "color", Qt.rgba(1, 1, 1, .10))
        mousePress(handle, edgeX, handle.height / 2)
        compare(capsule.color, Qt.rgba(1, 1, 1, .05))
        compare(requests, 0)
        mouseRelease(handle, edgeX, handle.height / 2)
        compare(requests, 1)
        verify(rows.visible)
        compare(handle.Accessible.name, "Hide URL details")
        compare(handle.Accessible.checked, true)
        compare(chevron.rotation, 180)
        compare(handle.width, capsule.width)
        tryCompare(panel, "height", rows.height + testMetrics.px(6) + handle.height)
        fuzzyCompare(handle.mapToItem(panel, handle.width / 2, 0).x, panel.width / 2, .5)
        compare(handle.mapToItem(panel, 0, 0).y, rows.height + testMetrics.px(6))

        mouseClick(panel, edgeX, panel.height - handle.height / 2)
        compare(requests, 1)

        mouseClick(handle, handle.width / 2, handle.height / 2)
        compare(requests, 2)
        tryCompare(panel, "height", handle.height)
        compare(handle.width, panel.width)
        compare(chevron.rotation, 0)
        verify(!rows.visible)
    }
}
