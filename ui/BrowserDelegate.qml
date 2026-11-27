pragma ComponentBehavior: Bound

import QtQuick

Item {
    id: tile

    required property string name
    required property string iconName
    required property string shortcutHint
    required property bool selected
    required property color accent
    required property color textStrong
    required property color textFaint

    signal hovered()
    signal launchRequested()

    Accessible.role: Accessible.Button
    Accessible.name: name
    Accessible.description: shortcutHint === "" ? "" : qsTr("Shortcut: %1").arg(shortcutHint)
    Accessible.selected: selected
    Accessible.onPressAction: launchRequested()

    Column {
        width: parent.width
        spacing: 3

        Rectangle {
            width: 56
            height: width
            anchors.horizontalCenter: parent.horizontalCenter
            radius: 14
            color: mouse.containsMouse ? "#ffffff" : "#eef1f5"
            border.width: tile.selected ? 2 : 1
            border.color: tile.selected ? tile.accent : "#33f2f4f6"

            XdgIconLoader {
                anchors.fill: parent
                anchors.margins: 7
                iconName: tile.iconName
                fallbackText: tile.name.charAt(0).toUpperCase()
            }
        }

        Text {
            width: parent.width - 8
            anchors.horizontalCenter: parent.horizontalCenter
            text: tile.name
            color: tile.textStrong
            font.family: "Inter"
            font.pixelSize: 13
            font.weight: Font.Medium
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            Accessible.ignored: true
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: tile.shortcutHint
            color: tile.textFaint
            font.family: "Inter"
            font.pixelSize: 11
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
