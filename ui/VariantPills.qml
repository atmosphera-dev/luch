pragma ComponentBehavior: Bound

import QtQuick

// Top-aligned version chips in a scrollable drawer supplied by PickerSurface.
Item {
    id: history
    required property PickerMetrics metrics

    property var variants: []
    property int selection: 0
    property real spineHeight: 0
    signal selectRequested(int index)

    readonly property int cellHeight: metrics.px(20)
    readonly property int digitSize: metrics.px(11)
    readonly property int padH: metrics.px(4)
    readonly property int padV: metrics.px(6)
    readonly property int chipPadH: metrics.px(4.5)

    // At least two digits from the start so typical histories do not
    // resize the window as stages land. More digits remain readable.
    implicitWidth: Math.max(metrics.px(31), 2 * (padH + chipPadH) + Math.ceil(digitMetrics.advanceWidth))
    width: implicitWidth
    height: variants.length >= 2 ? spineHeight : 0
    visible: height > 0
    Accessible.role: Accessible.List
    Accessible.name: qsTr("URL history")

    TextMetrics {
        id: digitMetrics
        font.family: "JetBrains Mono"
        font.pixelSize: history.digitSize
        text: "0".repeat(Math.max(2, String(history.variants.length - 1).length))
    }

    ListView {
        id: list
        anchors.fill: parent
        anchors.leftMargin: history.padH
        anchors.rightMargin: history.padH
        anchors.topMargin: history.padV
        anchors.bottomMargin: history.padV
        model: history.variants
        currentIndex: history.selection
        verticalLayoutDirection: ListView.TopToBottom
        spacing: history.metrics.px(4)
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height
        clip: true
        function keepSelectionVisible() {
            if (currentIndex >= 0 && height > 0)
                positionViewAtIndex(currentIndex, ListView.Contain)
        }
        onCurrentIndexChanged: keepSelectionVisible()
        onHeightChanged: keepSelectionVisible()

        delegate: Item {
            id: cell
            required property int index
            required property var modelData
            readonly property bool selected: index === history.selection
            width: list.width
            height: history.cellHeight
            Accessible.role: Accessible.RadioButton
            Accessible.name: qsTr("Version %1: %2").arg(index).arg(modelData.label)
            Accessible.description: modelData.url
            Accessible.checkable: true
            Accessible.checked: selected
            Accessible.onPressAction: history.selectRequested(index)

            Rectangle {
                anchors.fill: parent
                radius: history.metrics.length(6)
                color: mouse.pressed ? Qt.rgba(1, 1, 1, .24)
                     : cell.selected ? Qt.rgba(1, 1, 1, .16)
                     : mouse.containsMouse ? Qt.rgba(1, 1, 1, .08) : "transparent"
            }

            Text {
                anchors.centerIn: parent
                anchors.alignWhenCentered: false
                text: String(cell.index)
                font.family: "JetBrains Mono"
                font.pixelSize: history.digitSize
                color: cell.selected ? "#f2f4f6" : "#9a9da2"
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
