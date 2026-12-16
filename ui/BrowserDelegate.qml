pragma ComponentBehavior: Bound

import QtQuick

Item {
    id: tile

    required property PickerMetrics metrics
    required property string name
    required property string iconName
    required property string shortcutHint
    required property bool selected
    required property color accent
    required property color textStrong
    required property color textFaint

    signal hovered()
    signal launchRequested()

    function cardFill(isSelected, isHovered) {
        return isSelected ? Qt.rgba(1, 1, 1, .08) : (isHovered ? Qt.rgba(1, 1, 1, .04) : "transparent")
    }

    Accessible.role: Accessible.Button
    Accessible.name: name
    Accessible.description: shortcutHint === "" ? "" : qsTr("Shortcut: %1").arg(shortcutHint)
    Accessible.selected: selected
    Accessible.onPressAction: launchRequested()

    Rectangle {
        id: selectionFrame
        objectName: "browser-selection-frame"
        anchors.fill: parent
        radius: tile.metrics.length(12)
        antialiasing: true
        color: tile.cardFill(tile.selected, mouse.containsMouse)
        border.width: tile.selected ? Math.max(1, tile.metrics.px(1.5)) : 0
        border.color: tile.accent
    }

    Column {
        anchors.centerIn: parent
        width: parent.width - 2 * tile.metrics.px(6)
        spacing: tile.metrics.px(3)

        Rectangle {
            width: tile.metrics.px(56)
            height: width
            anchors.horizontalCenter: parent.horizontalCenter
            radius: tile.metrics.length(14)
            color: mouse.containsMouse || tile.selected ? "#ffffff" : "#eef1f5"
            border.width: tile.metrics.px(1)
            border.color: "#33f2f4f6"

            XdgIconLoader {
                metrics: tile.metrics
                anchors.fill: parent
                anchors.margins: tile.metrics.px(7)
                iconName: tile.iconName
                fallbackText: tile.name.charAt(0).toUpperCase()
            }
        }

        Text {
            width: parent.width - tile.metrics.px(8)
            anchors.horizontalCenter: parent.horizontalCenter
            text: tile.name
            color: tile.textStrong
            font.family: "Inter"
            font.pixelSize: tile.metrics.px(13)
            font.weight: Font.Medium
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            Accessible.ignored: true
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: tile.shortcutHint
            color: tile.selected ? tile.textStrong : tile.textFaint
            font.family: "Inter"
            font.pixelSize: tile.metrics.px(11)
            font.weight: Font.Bold
            horizontalAlignment: Text.AlignHCenter
            Accessible.ignored: true
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onEntered: tile.hovered()
        onClicked: tile.launchRequested()
    }
}
