pragma ComponentBehavior: Bound

import QtQuick

// One bound, scrollable rail. Its surface is supplied by PickerSurface;
// the rail exposes the geometry of the visible selection opening.
Item {
    id: history

    property var variants: []
    property int selection: 0
    property real maxHeight: 0
    signal selectRequested(int index)

    readonly property int cellHeight: 20
    readonly property int digitSize: 9
    readonly property int padH: 5
    readonly property real openingTop: Math.max(0, Math.round(selection * cellHeight - list.contentY))
    readonly property real openingHeight: Math.max(0, Math.min(height,
        Math.round((selection + 1) * cellHeight - list.contentY)) - openingTop)

    // At least two digits from the start so typical histories do not
    // resize the window as stages land. More digits remain readable.
    implicitWidth: 2 * padH + Math.ceil(digitMetrics.advanceWidth)
    width: implicitWidth
    height: Math.min(maxHeight, variants.length * cellHeight)
    visible: height > 0
    Accessible.role: Accessible.List
    Accessible.name: qsTr("URL history")

    TextMetrics {
        id: digitMetrics
        font.family: "Luch Labels"
        font.pixelSize: history.digitSize
        text: "0".repeat(Math.max(2, String(history.variants.length - 1).length))
    }

    ListView {
        id: list
        anchors.fill: parent
        model: history.variants
        currentIndex: history.selection
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height
        clip: true
        onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
        onHeightChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)

        delegate: Item {
            id: cell
            required property int index
            required property var modelData
            readonly property bool selected: index === history.selection
            width: history.width
            height: history.cellHeight
            Accessible.role: Accessible.RadioButton
            Accessible.name: qsTr("Version %1: %2").arg(index).arg(modelData.label)
            Accessible.description: modelData.url
            Accessible.checkable: true
            Accessible.checked: selected
            Accessible.onPressAction: history.selectRequested(index)

            Rectangle {
                anchors.fill: parent
                anchors.margins: 2
                radius: 3
                visible: mouse.containsMouse
                color: mouse.pressed ? "#33ffffff" : "#14ffffff"
            }

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                visible: cell.index < history.variants.length - 1
                color: "#24f0f1f1"
            }

            Text {
                anchors.centerIn: parent
                anchors.alignWhenCentered: false
                text: String(cell.index)
                font.family: "Luch Labels"
                font.pixelSize: history.digitSize
                color: cell.selected ? "#f2f4f6" : "#c5c5c5"
                Accessible.ignored: true
            }

            MouseArea {
                id: mouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: history.selectRequested(cell.index)
            }
        }
    }
}
