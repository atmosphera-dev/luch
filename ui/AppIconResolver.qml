import QtQuick

// For icons that the system draws: the name is the absolute path of an app.
QtObject {
    property string name: ""
    property int size: 0
    readonly property url path: found ? "image://appicon/" + encodeURIComponent(name) : ""
    readonly property bool found: /^(\/|[A-Za-z]:[\\/]|\\\\)/.test(name)
}
