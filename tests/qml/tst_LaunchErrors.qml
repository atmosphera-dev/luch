import QtQuick
import QtTest
import "../../ui" as UI

// The real picker over fake context objects: errors belong to their target.
TestCase {
    id: fixture
    name: "LaunchErrors"
    when: windowShown

    property QtObject queue: QtObject {
        property int count: 2
        property int cursor: 0
        property string currentRaw: "https://a.example.test/"
        property string currentIdentity: "1"
        property string currentProcessing: ""
        property var currentPayload: ({ original: { url: currentRaw }, trace: [] })
        signal payloadChanged()
        signal currentChanged()
        signal targetRemoved(var identity)
    }
    property ListModel browserRegistry: ListModel {
        function execAt(row) { return "browser %u" }
        function idAt(row) { return "browser" }
        function dbusActivatableAt(row) { return false }
        ListElement { name: "Capture"; iconName: ""; shortcutHint: "C" }
    }
    property QtObject settings: QtObject {
        property bool showDissection: false
        property string errorString: ""
    }
    property QtObject backgroundEffect: QtObject {
        property bool blurAvailable: true
        function setBlurRects(rects) {}
        function setSilhouette(points) {}
    }
    property QtObject launcher: QtObject {
        property int launches: 0
        signal launchFailed(var identity, string message)
        function setPresentedUrl(url) {}
        function launch() { ++launches; return true }
    }
    property QtObject urlTools: QtObject {
        function eTLDPlusOne(host) { return host }
        function normalizeDomain(host) { return host }
    }
    property var pluginRoster: []

    Component { id: pickerComponent; UI.Main {} }

    function select(identity) {
        queue.currentIdentity = identity
        queue.currentChanged()
        queue.payloadChanged()
    }

    function init() {
        select("1")
        launcher.launches = 0
    }

    function test_error_follows_its_target() {
        const picker = createTemporaryObject(pickerComponent, fixture)
        verify(picker)
        compare(picker.launchError, "")
        launcher.launchFailed(1, "first failed")
        compare(picker.launchError, "first failed")
        select("2")
        compare(picker.launchError, "")
        launcher.launchFailed(1, "failed again while hidden")
        compare(picker.launchError, "")
        launcher.launchFailed(2, "second failed")
        compare(picker.launchError, "second failed")
        select("1")
        compare(picker.launchError, "failed again while hidden")
    }

    function test_retry_and_removal_clear_only_their_own() {
        const picker = createTemporaryObject(pickerComponent, fixture)
        verify(picker)
        launcher.launchFailed(1, "first failed")
        launcher.launchFailed(2, "second failed")
        picker.launchAt(0)
        compare(launcher.launches, 1)
        compare(picker.launchError, "")
        select("2")
        compare(picker.launchError, "second failed")
        queue.targetRemoved(1)
        compare(picker.launchError, "second failed")
        queue.targetRemoved(2)
        compare(picker.launchError, "")
    }
}
