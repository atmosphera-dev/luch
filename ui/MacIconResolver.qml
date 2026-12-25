import QtQuick

QtObject {
    property string name: ""
    property int size: 0
    readonly property url path: found ? "image://appicon/" + encodeURIComponent(name) : ""
    readonly property bool found: name.startsWith("/")
}
