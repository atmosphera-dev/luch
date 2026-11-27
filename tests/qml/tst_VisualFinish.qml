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
    FontMetrics { id: lightFont; font.family: "Luch Labels"; font.pixelSize: testMetrics.px(9) }

    Item {
        id: stage
        anchors.fill: parent

        Item { id: faceItem; anchors.centerIn: parent; width: 400; height: 150 }

        UI.PickerSurface {
            id: glass
            metrics: testMetrics
            anchors.fill: parent
            face: Qt.rect(120, 165, faceItem.width, faceItem.height)
            rail: Qt.rect(pills.x, pills.y, pills.width, pills.height)
            railOpening: Qt.rect(pills.x, pills.y + pills.openingTop, pills.width, pills.openingHeight)
            railDividers: pills.dividerOffsets.map(y => pills.y + y)
            topDrawer: Qt.rect(162, 113, 316, 52)
            bottomDrawer: Qt.rect(162, 315, 316, 148)
        }

        UI.VariantPills {
            id: pills
            metrics: testMetrics
            anchors.right: faceItem.left
            anchors.top: faceItem.top
            anchors.topMargin: testMetrics.px(16)
            maxHeight: fixture.laneHeight
        }
    }

    Component { id: lightsComponent; UI.LightsStrip { width: 500; metrics: testMetrics } }

    function makeVariants(n) {
        return Array.from({ length: n }, (_, i) => ({ url: "https://v" + i + ".example/", label: "version " + i }))
    }
    function init() {
        laneHeight = 100
        pills.variants = makeVariants(2)
        pills.selection = 0
    }
    function test_font_loads_as_luch_labels() {
        tryCompare(labelFont, "status", FontLoader.Ready)
        compare(labelFont.name, "Luch Labels")
    }
    function test_original_only_tab() {
        pills.variants = makeVariants(1)
        compare(pills.height, pills.cellHeight)
        compare(pills.x + pills.width, faceItem.x)
        compare(pills.y, faceItem.y + testMetrics.px(16))
        compare(pills.openingTop, 0)
        compare(pills.openingHeight, pills.cellHeight)
        const view = pills.children.find(item => item instanceof ListView)
        tryVerify(() => view.itemAtIndex(0) !== null)
        compare(view.itemAtIndex(0).Accessible.checked, true)
    }
    function test_counts_and_bounds() {
        for (const n of [2, 6, 7, 8, 9, 10, 29]) {
            pills.variants = makeVariants(n)
            compare(pills.height, Math.min(laneHeight, n * pills.cellHeight))
            verify(pills.height > 0 && pills.width > 0)
            compare(pills.x + pills.width, faceItem.x)
            compare(pills.y, faceItem.y + testMetrics.px(16))
        }
    }
    function test_width_stable_across_counts() {
        const firstWidth = pills.width
        for (const n of [7, 10, 29, 99]) {
            pills.variants = makeVariants(n)
            compare(pills.width, firstWidth)
        }
    }
    function test_digit_size_stable() {
        const size = pills.digitSize
        pills.variants = makeVariants(110)
        compare(pills.digitSize, size)
        compare(size, 10)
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
        tryVerify(() => Math.abs(label.x + label.width / 2 - cell.width / 2) <= .5)
        tryVerify(() => Math.abs(label.y + label.height / 2 - cell.height / 2) <= .5)
        verify(label.x >= pills.padH - .5)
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
        tryVerify(() => pills.openingHeight > 0)
        verify(pills.openingTop + pills.openingHeight <= pills.height)
    }
    function test_selection_opens_without_moving_rail() {
        pills.variants = makeVariants(3)
        const geometry = [pills.x, pills.y, pills.width, pills.height]
        pills.selection = 2
        compare([pills.x, pills.y, pills.width, pills.height], geometry)
        compare(pills.openingTop, pills.cellHeight * 2)
        compare(pills.openingHeight, pills.cellHeight)
        compare(glass.railDividers, [pills.y + 22, pills.y + 44])
        const view = pills.children.find(item => item instanceof ListView)
        compare(view.itemAtIndex(2).Accessible.checked, true)
        compare(view.itemAtIndex(0).Accessible.checked, false)
    }
    function test_blur_rects_track_add_remove() {
        function at(x, y) {
            return glass.blurRects.some(r => x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height)
        }
        const x = pills.x + 4
        const shortTail = pills.y + pills.height + 7
        verify(at(x, pills.y + 20))
        verify(!at(x, shortTail))
        pills.variants = makeVariants(5)
        verify(at(x, shortTail))
        pills.variants = makeVariants(1)
        verify(!at(x, shortTail))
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
        for (const n of [5, 9]) {
            const roster = Array.from({ length: n }, (_, i) => ({ id: "p" + i, title: "plugin " + i, loaded: true }))
            const strip = createTemporaryObject(lightsComponent, fixture, { roster: roster })
            verify(strip)
            const productionHeight = strip.lightSize + strip.labelGap + lightFont.height
            tryVerify(() => Math.abs(strip.implicitHeight - productionHeight) <= 1,
                1000, "measured=" + strip.implicitHeight + "; expected=" + productionHeight)
            compare(strip.stateFor("p0"), "dim")
            strip.processing = "p0"
            compare(strip.stateFor("p0"), "shimmer")
            strip.trace = [{ plugin: "p0", data: { url: "https://resolved.test/" } }]
            compare(strip.stateFor("p0"), "shimmer")
            strip.processing = ""
            compare(strip.stateFor("p0"), "amber")
        }
    }
}
