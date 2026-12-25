import QtQuick
import QtTest
import "../../ui" as UI

TestCase {
    name: "IconResolver"
    width: 100
    height: 100
    // Items report themselves as hidden unless their window is shown.
    visible: true
    when: windowShown

    Component {
        id: iconComponent
        UI.IconResolver { size: 48 }
    }
    UI.PickerMetrics { id: testMetrics }
    Component {
        id: browserIconComponent
        UI.BrowserIcon { metrics: testMetrics; width: 48; height: 48; fallbackText: "F" }
    }
    SignalSpy { id: monogramChanges; signalName: "visibleChanged" }

    function localFile(path) {
        return decodeURIComponent(Qt.resolvedUrl(path).toString().slice("file://".length))
    }

    // On macOS the paths go through the app icon provider, which this test
    // does not have, so all of them fail to load there.
    function test_monogram_when_icon_cannot_load() {
        for (const name of ["", "/missing/Browser.app", localFile("tst_IconResolver.qml")]) {
            const icon = createTemporaryObject(browserIconComponent, this, { iconName: name })
            verify(icon)
            const monogram = findChild(icon, "browser-monogram")
            verify(monogram)
            tryCompare(monogram, "visible", true, 5000, `No letter for "${name}"`)
        }
    }

    function test_iconAndFallback() {
        if (Qt.platform.os !== "linux")
            skip("Exercises the Linux icon resolver")

        const image = Qt.resolvedUrl("../../assets/luch.svg").toString()
        const file = localFile("../../assets/luch.svg")
        const resolver = createTemporaryObject(iconComponent, this, { name: file })
        verify(resolver)
        tryCompare(resolver, "found", true)
        compare(resolver.path.toString(), image)

        resolver.name = "luch-missing-test-icon"
        tryCompare(resolver, "found", false)
        compare(resolver.path.toString(), "")

        const icon = createTemporaryObject(browserIconComponent, this)
        const monogram = findChild(icon, "browser-monogram")
        verify(monogram.visible)
        monogramChanges.target = monogram
        icon.iconName = file
        tryCompare(monogram, "visible", false)
        wait(50)
        compare(monogramChanges.count, 1, "The letter flashed while a good icon loaded")
    }
}
