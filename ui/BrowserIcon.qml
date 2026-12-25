import QtQuick

Item {
    id: iconRoot

    required property PickerMetrics metrics
    property string iconName: ""
    property string fallbackText: ""
    // A file can be found and still not load, for example a damaged one.
    readonly property bool missing: !icon.found || image.status === Image.Error

    IconResolver {
        id: icon
        name: iconRoot.iconName
        size: iconRoot.metrics.px(48)
    }

    Image {
        id: image
        anchors.fill: parent
        source: icon.path
        fillMode: Image.PreserveAspectFit
        visible: !iconRoot.missing
        smooth: true
        mipmap: true
    }

    Rectangle {
        objectName: "browser-monogram"
        anchors.fill: parent
        visible: iconRoot.missing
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
