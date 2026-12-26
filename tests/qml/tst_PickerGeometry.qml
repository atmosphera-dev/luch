import QtQuick
import QtTest
import "../../ui" as UI

TestCase {
    id: fixture
    name: "PickerGeometry"
    when: windowShown

    property QtObject queue: QtObject {
        property int count: 1
        property int cursor: 0
        property string currentRaw: "https://example.test/shop"
        property string currentIdentity: "1"
        property string currentProcessing: ""
        property var currentPayload: ({ original: { url: currentRaw }, trace: [] })
        signal payloadChanged()
        signal currentChanged()
        signal targetRemoved(string identity)
    }
    property ListModel browserRegistry: ListModel {
        ListElement { name: "Capture"; iconName: ""; shortcutHint: "C" }
        function execAt(row) { return "capture %u" }
        function idAt(row) { return "capture" }
        function dbusActivatableAt(row) { return false }
    }
    property QtObject settings: QtObject {
        property bool showDissection: false
        property string errorString: ""
        // Set to a bool to act like settings that cannot be saved.
        property var stuckAt: undefined
        onShowDissectionChanged: showDissection = stuckAt ?? showDissection
    }
    property QtObject backgroundEffect: QtObject {
        property bool blurAvailable: true
        property bool trimsWindow: false
        property var appliedRects: []
        function setBlurRects(rects) { appliedRects = rects }
        function setSilhouette(points) {}
    }
    property QtObject launcher: QtObject {
        property string presented: ""
        property string launched: ""
        property string copied: ""
        signal launchFailed(var identity, string message)
        function setPresentedUrl(url) { presented = url }
        function launch(exec, id, dbusActivatable) { launched = presented }
        function copyToClipboard(text) { copied = text }
    }
    property QtObject urlTools: QtObject {
        function eTLDPlusOne(host) { return host }
        function normalizeDomain(host) { return host }
    }
    property var pluginRoster: []

    Component { id: pickerComponent; UI.Main {} }

    function centeredGeometry(picker, face, browsers) {
        tryVerify(() => Math.abs(face.x + face.width / 2 - picker.width / 2) <= .5)
        tryVerify(() => Math.abs(face.y + face.height / 2 - picker.height / 2) <= .5)
        const center = browsers.mapToItem(face, browsers.width / 2, browsers.height / 2)
        verify(Math.abs(center.x - face.width / 2) <= .5)
        return [face.width, face.height, center.x, center.y]
    }

    function test_scaled_picker_and_actual_screen_cap() {
        failOnWarning(/Binding loop detected/)
        const original = queue.currentPayload
        try {
            const picker = createTemporaryObject(pickerComponent, fixture, { visible: true })
            verify(picker)
            const segments = Math.max(20, Math.ceil(picker.screen.width / 50))
            const longUrl = queue.currentRaw + "/" + "long-segment/".repeat(segments) + "file.html?x=42"
            queue.currentPayload = { original: { url: longUrl }, trace: [] }
            queue.payloadChanged()
            const face = findChild(picker.contentItem, "picker-face")
            const tileRow = findChild(picker.contentItem, "picker-browsers")
            const rail = findChild(picker.contentItem, "picker-history")
            const footer = findChild(picker.contentItem, "picker-footer")
            const glass = findChild(picker.contentItem, "picker-glass")
            tryCompare(tileRow, "count", 1)
            tryVerify(() => tileRow.itemAtIndex(0) !== null)
            const tile = tileRow.itemAtIndex(0)
            tryCompare(face, "width", Math.floor(picker.screen.width * .8))
            verify(footer.collapsed)
            compare(footer.presentedUrl, longUrl)
            const content = tile.children.find(item => item instanceof Column)
            const icon = content.children.find(item => item instanceof Rectangle)
            const label = content.children.find(item => item instanceof Text)
            const hit = tile.children.find(item => item instanceof MouseArea)
            verify(icon && label && hit)
            compare(icon.width, 62)
            compare(label.font.pixelSize, 14)
            compare([hit.width, hit.height], [114, 117])
            compare(footer.fontPx, 14)
            compare(rail.cellHeight, 22)
            compare(rail.height, 0)
            compare(rail.x + rail.width, face.x)
            compare(glass.face, Qt.rect(face.x, face.y, face.width, face.height))
            compare(glass.rail, Qt.rect(rail.x, rail.y, rail.width, rail.height))
            // The rail shoulder can clamp the top-left radius; the
            // unobstructed top-right corner measures the scaled radius.
            const topRightStart = glass.silhouette.find(p => p.y === face.y
                && p.x > face.x + face.width - 20)
            verify(topRightStart)
            fuzzyCompare(face.x + face.width - topRightStart.x, 13.2, 0.001)
            verify(!glass.blurRects.some(r => r.x < face.x))
            const copy = footer.children.find(item => item.Accessible.name === "Copy target")
            const copyHit = copy.children.find(item => item instanceof MouseArea)
            verify(copyHit)
            const left = copyHit.mapToItem(face, 0, 0).x
            const right = copyHit.mapToItem(face, copyHit.width, 0).x
            compare(copyHit.width, 30)
            verify(left >= 0 && face.width - right >= 9)
        } finally {
            queue.currentPayload = original
        }
    }

    function test_queue_and_drawer_preserve_face_and_browser_row() {
        const picker = createTemporaryObject(pickerComponent, fixture, { visible: true })
        verify(picker)
        const face = findChild(picker.contentItem, "picker-face")
        const browsers = findChild(picker.contentItem, "picker-browsers")
        const footer = findChild(picker.contentItem, "picker-footer")
        const rail = findChild(picker.contentItem, "picker-history")
        const glass = findChild(picker.contentItem, "picker-glass")
        verify(face && browsers && footer && rail && glass)
        tryCompare(browsers, "count", 1)
        tryCompare(picker.contentItem, "width", picker.width)
        wait(0)
        const single = centeredGeometry(picker, face, browsers)
        try {
            queue.count = 2
            wait(0)
            compare(centeredGeometry(picker, face, browsers), single)
            settings.showDissection = true
            tryVerify(() => glass.bottomDrawer.width === face.width - 2 * picker.drawerInset)
            compare(centeredGeometry(picker, face, browsers), single)
            compare(rail.height, 0)
            pluginRoster = Array.from({ length: 6 }, (_, i) => ({
                id: "p" + i, title: "A very long plugin title " + i, loaded: true
            }))
            tryVerify(() => glass.topDrawer.height > 0)
            compare(centeredGeometry(picker, face, browsers), single)
            compare(glass.topDrawer.x + glass.topDrawer.width / 2, face.x + face.width / 2)
            verify(glass.topDrawer.width <= glass.bottomDrawer.width)
            picker.variants = [{ url: picker.presentedUrl, label: "Original" },
                               { url: "https://example.test/", label: "Clean URLs" }]
            tryCompare(rail, "height", face.height - 40)
            compare(centeredGeometry(picker, face, browsers), single)
            compare(rail.y - face.y, 20)
            compare(face.y + face.height - rail.y - rail.height, 20)
            verify(glass.blurRects.some(r => r.x === rail.x && r.width === face.width + rail.width))
            const browserBottom = browsers.mapToItem(face, 0, browsers.height).y
            verify(footer.mapToItem(face, 0, 0).y > browserBottom)
        } finally {
            queue.count = 1
            settings.showDissection = false
            pluginRoster = []
        }
    }

    function test_drawers_align_in_both_anatomy_states() {
        pluginRoster = [{ id: "clean", title: "Clean URLs", loaded: true }]
        try {
            const picker = createTemporaryObject(pickerComponent, fixture, { visible: true })
            verify(picker)
            const glass = findChild(picker.contentItem, "picker-glass")
            verify(glass)
            tryVerify(() => glass.topDrawer.height > 0 && glass.bottomDrawer.height > 0)
            const crownHeight = glass.topDrawer.height
            const collapsedHeight = glass.bottomDrawer.height
            compare(glass.topDrawer.width, glass.bottomDrawer.width)
            compare(glass.topDrawer.x, glass.bottomDrawer.x)

            settings.showDissection = true
            tryVerify(() => glass.bottomDrawer.height > collapsedHeight)
            compare(glass.topDrawer.height, crownHeight)
            compare(glass.topDrawer.width, glass.bottomDrawer.width)
            compare(glass.topDrawer.x, glass.bottomDrawer.x)
        } finally {
            settings.showDissection = false
            pluginRoster = []
        }
    }

    function test_toggle_anatomy_updates_drawer_and_submitted_blur() {
        const picker = createTemporaryObject(pickerComponent, fixture, { visible: true })
        verify(picker)
        const face = findChild(picker.contentItem, "picker-face")
        const browsers = findChild(picker.contentItem, "picker-browsers")
        const glass = findChild(picker.contentItem, "picker-glass")
        const handle = findChild(picker.contentItem, "anatomy-handle")
        verify(face && browsers && glass && handle)
        const maximumWidth = face.width - 2 * picker.drawerInset
        tryVerify(() => glass.bottomDrawer.width === maximumWidth)
        const initialGeometry = centeredGeometry(picker, face, browsers)
        const drawer = glass.bottomDrawer
        // Copy the rectangle's values; QML property references stay live.
        const collapsedDrawer = Qt.rect(drawer.x, drawer.y, drawer.width, drawer.height)
        compare(collapsedDrawer.y, face.y + face.height)
        compare(handle.width, collapsedDrawer.width)
        compare(handle.height, 24)
        const handleTop = handle.mapToItem(picker.contentItem, 0, 0).y
        compare(collapsedDrawer.y + collapsedDrawer.height - handleTop, 24)
        const collapsedRects = glass.blurRects
        compare(backgroundEffect.appliedRects, collapsedRects)

        try {
            mouseClick(handle, 12, handle.height / 2)
            compare(settings.showDissection, true)
            compare(picker.anatomyExpanded, true)
            tryVerify(() => glass.bottomDrawer.height > collapsedDrawer.height)
            compare(centeredGeometry(picker, face, browsers), initialGeometry)
            const openDrawer = glass.bottomDrawer
            compare(openDrawer.width, collapsedDrawer.width)
            compare(openDrawer.x, collapsedDrawer.x)
            compare(openDrawer.y, face.y + face.height)
            fuzzyCompare(openDrawer.x + openDrawer.width / 2, face.x + face.width / 2, .5)
            const insideOpenDrawer = Qt.point(openDrawer.x + openDrawer.width / 2,
                                               openDrawer.y + collapsedDrawer.height + 1)
            tryVerify(() => backgroundEffect.appliedRects.some(rect =>
                insideOpenDrawer.x >= rect.x && insideOpenDrawer.x < rect.x + rect.width
                && insideOpenDrawer.y >= rect.y && insideOpenDrawer.y < rect.y + rect.height))
            compare(backgroundEffect.appliedRects, glass.blurRects)

            mouseClick(handle, handle.width / 2, handle.height / 2)
            compare(settings.showDissection, false)
            compare(picker.anatomyExpanded, false)
            compare(centeredGeometry(picker, face, browsers), initialGeometry)
            tryCompare(glass, "bottomDrawer", collapsedDrawer)
            tryCompare(backgroundEffect, "appliedRects", collapsedRects)
        } finally {
            settings.showDissection = false
        }
    }

    function test_a_trimmed_window_stays_when_the_details_open() {
        backgroundEffect.trimsWindow = true
        try {
            const picker = createTemporaryObject(pickerComponent, fixture, { visible: true })
            verify(picker)
            const face = findChild(picker.contentItem, "picker-face")
            const glass = findChild(picker.contentItem, "picker-glass")
            tryCompare(findChild(picker.contentItem, "picker-browsers"), "count", 1)
            wait(0)
            tryVerify(() => picker.contentItem.height === picker.height)
            const closed = glass.bottomDrawer.height
            const heights = []
            picker.heightChanged.connect(() => heights.push(picker.height))
            for (const open of [true, false]) {
                settings.showDissection = open
                tryVerify(() => glass.bottomDrawer.height > closed === open)
                wait(0)
                compare(heights, [])
                compare(face.y + face.height / 2, picker.height / 2)
                if (open)
                    compare(picker.height, face.height + 2 * (glass.bottomDrawer.height + picker.edgePad))
            }
        } finally {
            backgroundEffect.trimsWindow = false
            settings.showDissection = false
        }
    }

    function select(identity) {
        queue.currentIdentity = identity
        queue.currentChanged()
        queue.payloadChanged()
    }

    function test_red_verdict_opens_each_target_until_dismissed() {
        const original = queue.currentPayload
        const originalIdentity = queue.currentIdentity
        const flagged = { original: original.original, detected: [{ verdict: "phishing" }] }
        queue.currentPayload = flagged
        try {
            const picker = createTemporaryObject(pickerComponent, fixture, { visible: true })
            verify(picker)
            compare(picker.anatomyExpanded, true)
            compare(settings.showDissection, false)
            picker.toggleAnatomy()
            compare(picker.anatomyExpanded, false)
            compare(settings.showDissection, false)

            queue.payloadChanged()
            compare(picker.anatomyExpanded, false)

            queue.currentIdentity = "2"
            queue.currentChanged()
            queue.payloadChanged()
            compare(picker.anatomyExpanded, true)
            compare(settings.showDissection, false)
        } finally {
            queue.currentIdentity = originalIdentity
            queue.currentPayload = original
            queue.currentChanged()
            queue.payloadChanged()
        }
    }

    function test_panel_toggles_when_settings_cannot_be_saved_data() {
        return [{ tag: "saved closed", saved: false }, { tag: "saved open", saved: true }]
    }

    function test_panel_toggles_when_settings_cannot_be_saved(data) {
        const original = queue.currentPayload
        settings.showDissection = data.saved
        settings.stuckAt = data.saved
        try {
            const picker = createTemporaryObject(pickerComponent, fixture, { visible: true })
            verify(picker)
            const handle = findChild(picker.contentItem, "anatomy-handle")
            verify(handle)
            compare(picker.anatomyExpanded, data.saved)
            for (const expected of [!data.saved, data.saved, !data.saved]) {
                mouseClick(handle, handle.width / 2, handle.height / 2)
                compare(picker.anatomyExpanded, expected)
                compare(settings.showDissection, data.saved, "The saved value stays")
            }

            if (picker.anatomyExpanded)
                mouseClick(handle, handle.width / 2, handle.height / 2)
            compare(picker.anatomyExpanded, false)
            queue.currentPayload = { original: original.original, detected: [{ verdict: "phishing" }] }
            select("2")
            compare(picker.anatomyExpanded, true, "A dangerous link opens the panel")
            mouseClick(handle, handle.width / 2, handle.height / 2)
            compare(picker.anatomyExpanded, false)
        } finally {
            settings.stuckAt = undefined
            settings.showDissection = false
            queue.currentPayload = original
            select("1")
        }
    }

    function test_panel_follows_saved_settings_after_a_failed_save() {
        settings.stuckAt = false
        try {
            const picker = createTemporaryObject(pickerComponent, fixture, { visible: true })
            verify(picker)
            picker.toggleAnatomy()
            compare(picker.anatomyExpanded, true)
            compare(settings.showDissection, false, "Not saved")

            settings.stuckAt = undefined
            settings.showDissection = true // saved from the tray
            compare(picker.anatomyExpanded, true)
            settings.showDissection = false
            compare(picker.anatomyExpanded, false)
        } finally {
            settings.stuckAt = undefined
            settings.showDissection = false
        }
    }

    function test_alert_line_shows_settings_errors_after_more_urgent_ones() {
        const original = queue.currentPayload
        try {
            const picker = createTemporaryObject(pickerComponent, fixture, { visible: true })
            verify(picker)
            const alert = findChild(picker.contentItem, "picker-alert")
            verify(alert)
            compare(alert.visible, false)
            settings.errorString = "Settings not saved"
            compare(alert.text, "Settings not saved")
            tryCompare(alert, "visible", true)

            queue.currentPayload = { original: original.original,
                                     detected: [{ verdict: "phishing", source: "list" }] }
            queue.payloadChanged()
            compare(alert.text, "Flagged by list")
            launcher.launchFailed(1, "Launch failed")
            compare(alert.text, "Launch failed")
        } finally {
            settings.errorString = ""
            queue.currentPayload = original
        }
    }

    function test_launch_and_copy_get_the_url_as_written() {
        const original = queue.currentPayload
        const url = "https://User:pw@EXAMPLE.test:443/a%2Fb/%E2%82%AC?q=x%26y+z&bad=%zz#%20"
        queue.currentPayload = { original: { url: url }, trace: [] }
        try {
            const picker = createTemporaryObject(pickerComponent, fixture, { visible: true })
            verify(picker)
            const footer = findChild(picker.contentItem, "picker-footer")
            verify(footer.parts.tail.startsWith("/\u20ac?"))
            picker.launchAt(0)
            compare(launcher.launched, url)
            footer.copyRequested()
            compare(launcher.copied, url)
        } finally {
            queue.currentPayload = original
        }
    }
}
