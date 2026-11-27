pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes

Item {
    id: chrome

    required property PickerMetrics metrics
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
            width: chrome.metrics.px(16)
            height: chrome.metrics.px(24)
            radius: chrome.metrics.length(6)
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
                id: chevron
                anchors.centerIn: parent
                width: chrome.metrics.length(4)
                height: chrome.metrics.length(10)
                ShapePath {
                    fillColor: "transparent"
                    strokeColor: chrome.ink
                    strokeWidth: chrome.metrics.length(1.25)
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    startX: arrow.back ? chevron.width : 0
                    startY: 0
                    PathLine { x: arrow.back ? 0 : chevron.width; y: chevron.height / 2 }
                    PathLine { x: arrow.back ? chevron.width : 0; y: chevron.height }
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
