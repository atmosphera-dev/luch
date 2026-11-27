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
    }
    property QtObject settings: QtObject { property bool showDissection: false }
    property QtObject backgroundEffect: QtObject { function setBlurRects(rects) {} }
    property QtObject launcher: QtObject { signal launchFailed(string message) }
    property QtObject urlTools: QtObject { function eTLDPlusOne(host) { return host } }
    property var pluginRoster: []

    Component { id: pickerComponent; UI.Main {} }

    function centeredGeometry(picker, face, browsers) {
        verify(Math.abs(face.x + face.width / 2 - picker.width / 2) <= .5)
        verify(Math.abs(face.y + face.height / 2 - picker.height / 2) <= .5)
        const center = browsers.mapToItem(face, browsers.width / 2, browsers.height / 2)
        verify(Math.abs(center.x - face.width / 2) <= .5)
        return [face.width, face.height, center.x, center.y]
    }

    function test_queue_and_drawer_preserve_face_and_browser_row() {
        const picker = createTemporaryObject(pickerComponent, fixture, { visible: true })
        verify(picker)
        const face = findChild(picker.contentItem, "picker-face")
        const browsers = findChild(picker.contentItem, "picker-browsers")
        const footer = findChild(picker.contentItem, "picker-footer")
        verify(face && browsers && footer)
        tryCompare(browsers, "count", 1)
        tryCompare(picker.contentItem, "width", picker.width)
        wait(0)
        const single = centeredGeometry(picker, face, browsers)
        queue.count = 2
        wait(0)
        compare(centeredGeometry(picker, face, browsers), single)
        settings.showDissection = true
        wait(0)
        compare(centeredGeometry(picker, face, browsers), single)
        const browserBottom = browsers.mapToItem(face, 0, browsers.height).y
        verify(footer.mapToItem(face, 0, 0).y > browserBottom)
        queue.count = 1
        settings.showDissection = false
    }
}
