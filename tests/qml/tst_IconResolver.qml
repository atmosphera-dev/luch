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
        // A Windows path has no slash before its drive.
        return decodeURIComponent(Qt.resolvedUrl(path).toString())
            .replace(/^file:\/\/(\/(?=[A-Za-z]:))?/, "")
    }

    // On macOS and Windows the paths go through the app icon provider, which
    // this test does not have, so all of them fail to load there.
    function test_monogram_when_icon_cannot_load() {
        for (const name of ["", "/missing/Browser.app", localFile("tst_IconResolver.qml")]) {
            const icon = createTemporaryObject(browserIconComponent, this, { iconName: name })
            verify(icon)
            const monogram = findChild(icon, "browser-monogram")
            verify(monogram)
            tryCompare(monogram, "visible", true, 5000, `No letter for "${name}"`)
        }
    }

    Component {
        id: appIconComponent
        UI.AppIconResolver {}
    }

    function test_app_icons_need_an_absolute_path_data() {
        return [
            { tag: "macOS", name: "/Applications/A b.app", found: true },
            { tag: "Windows", name: "C:\\A b\\c.exe", found: true },
            { tag: "Windows, slashes", name: "d:/a/c.exe", found: true },
            { tag: "network share", name: "\\\\host\\c.exe", found: true },
            { tag: "name only", name: "firefox", found: false },
            { tag: "drive without a path", name: "C:c.exe", found: false },
            { tag: "nothing", name: "", found: false }
        ]
    }

    function test_app_icons_need_an_absolute_path(row) {
        const resolver = createTemporaryObject(appIconComponent, this, { name: row.name })
        verify(resolver)
        compare(resolver.found, row.found)
        compare(decodeURIComponent(resolver.path.toString()),
                row.found ? "image://appicon/" + row.name : "")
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
