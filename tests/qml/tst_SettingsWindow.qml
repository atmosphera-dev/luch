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
}
