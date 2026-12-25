import QtQuick
import QtTest
import "../../ui" as UI

TestCase {
    id: fixture
    name: "SettingsWindow"
    when: windowShown

    Component {
        id: storeComponent
        QtObject {
            property bool showDissection: false
            property bool logPayload: false
            property string errorString: ""
        }
    }
    Component { id: windowComponent; UI.SettingsWindow {} }

    function test_switch_writes_its_own_setting_data() {
        return [
            { tag: "bottom panel", control: "showDissectionSwitch", setting: "showDissection", other: "logPayload" },
            { tag: "log payload", control: "logPayloadSwitch", setting: "logPayload", other: "showDissection" }
        ]
    }

    function test_switch_writes_its_own_setting(row) {
        const store = createTemporaryObject(storeComponent, fixture)
        const window = createTemporaryObject(windowComponent, fixture, { settings: store })
        verify(window)
        const control = findChild(window.contentItem, row.control)
        verify(control)
        // Until the first layout both rows sit at the top.
        const first = findChild(window.contentItem, "showDissectionSwitch")
        const last = findChild(window.contentItem, "logPayloadSwitch")
        tryVerify(() => last.mapToItem(null, 0, 0).y
            >= first.mapToItem(null, 0, first.height).y)
        mouseClick(control)
        compare(store[row.setting], true)
        compare(store[row.other], false)
        compare(control.on, true)
        mouseClick(control)
        compare(store[row.setting], false)
        compare(control.on, false)
    }

    function test_error_appears_below_the_switches() {
        const store = createTemporaryObject(storeComponent, fixture)
        const window = createTemporaryObject(windowComponent, fixture, { settings: store })
        verify(window)
        const error = findChild(window.contentItem, "settingsError")
        const lastSwitch = findChild(window.contentItem, "logPayloadSwitch")
        verify(error && lastSwitch)
        compare(error.visible, false)
        const usualHeight = window.height

        store.errorString = "Settings not saved: /somewhere/settings.json: disk full"
        tryCompare(error, "visible", true)
        compare(error.text, store.errorString)
        tryVerify(() => window.height > usualHeight)
        tryVerify(() => error.mapToItem(null, 0, 0).y
            >= lastSwitch.mapToItem(null, 0, lastSwitch.height).y)
        verify(error.mapToItem(null, 0, error.height).y <= window.height)

        store.errorString = ""
        tryCompare(window, "height", usualHeight)
    }
}
