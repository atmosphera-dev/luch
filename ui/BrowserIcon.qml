import QtQuick

Item {
    id: iconRoot

    required property PickerMetrics metrics
    property string iconName: ""
    property string fallbackText: ""

    IconResolver {
        id: icon
        name: iconRoot.iconName
        size: iconRoot.metrics.px(48)
    }

    Image {
        anchors.fill: parent
        source: icon.path
        fillMode: Image.PreserveAspectFit
        visible: icon.found
        smooth: true
        mipmap: true
    }

    Rectangle {
        anchors.fill: parent
        visible: !icon.found
        radius: width / 2
        color: "#e2e8f0"

        Text {
            anchors.centerIn: parent
            text: iconRoot.fallbackText
            color: "#475569"
            font.family: "Inter"
            font.pixelSize: iconRoot.metrics.px(18)
            font.weight: Font.DemiBold
        }
    }
}
