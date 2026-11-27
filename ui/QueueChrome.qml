pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes

Item {
    id: chrome

    required property int cursor
    required property int count
    required property color ink
    signal moveRequested(int delta)

    Repeater {
        model: [-1, 1]
        delegate: Rectangle {
            id: arrow
            required property int modelData
            readonly property bool back: modelData < 0
            width: 16
            height: 24
            radius: 6
            anchors.left: back ? chrome.left : undefined
            anchors.right: back ? undefined : chrome.right
            anchors.verticalCenter: parent.verticalCenter
            enabled: back ? chrome.cursor > 0 : chrome.cursor < chrome.count - 1
            opacity: enabled ? 1 : .35
            color: mouse.containsMouse ? "#26f2f4f6" : "transparent"
            Accessible.role: Accessible.Button
            Accessible.name: back ? qsTr("Previous target") : qsTr("Next target")
            Accessible.onPressAction: if (enabled) chrome.moveRequested(modelData)

            Shape {
                anchors.centerIn: parent
                width: 4
                height: 10
                ShapePath {
                    fillColor: "transparent"
                    strokeColor: chrome.ink
                    strokeWidth: 1.25
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    startX: arrow.back ? 4 : 0
                    startY: 0
                    PathLine { x: arrow.back ? 0 : 4; y: 5 }
                    PathLine { x: arrow.back ? 4 : 0; y: 10 }
                }
            }

            MouseArea {
                id: mouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: chrome.moveRequested(arrow.modelData)
            }
        }
    }
}
