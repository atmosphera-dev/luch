import QtQuick

Loader {
    id: resolver

    property string name: ""
    property int size: 0
    readonly property url path: backend?.path ?? ""
    readonly property bool found: backend?.found ?? false
    readonly property var backend: item

    source: Qt.platform.os === "linux"
        ? Qt.resolvedUrl("XdgIconResolver.qml")
        : Qt.resolvedUrl("AppIconResolver.qml")

    Binding {
        target: resolver.backend
        property: "name"
        value: resolver.name
        when: resolver.backend !== null
    }

    Binding {
        target: resolver.backend
        property: "size"
        value: resolver.size
        when: resolver.backend !== null
    }
}
