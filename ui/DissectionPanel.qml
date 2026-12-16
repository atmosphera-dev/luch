pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import "decompose.js" as Decompose

// Bottom panel — URL anatomy for the presented URL: scheme / host /
// domain (eTLD+1, via the engine) / port / path / query / fragment.
// host renders as the subdomain PREFIX of the eTLD+1 ("debounce." for
// debouce.example.com — never the domain itself); absent query /
// fragment render as dim "none"; the query keeps its "?" prefix; a
// scheme-default port renders as the number, dimmed. The pull stays
// visible when the rows are collapsed.
Item {
    id: dissection
    required property PickerMetrics metrics

    property string presentedUrl: ""
    required property var domainParser
    required property bool expanded
    signal toggleRequested()

    readonly property var parts: Decompose.decompose(presentedUrl)
    readonly property string domain:
        parts.host !== "" ? domainParser.eTLDPlusOne(parts.host) : ""
    // Subdomain prefix of the eTLD+1 — "debounce." for
    // debounce.example.com; "" when the host IS the bare domain.
    readonly property string hostPrefix:
        parts.host !== "" && domain !== ""
        && parts.host.endsWith("." + domain)
        ? parts.host.substring(0, parts.host.length - domain.length)
        : ""
    readonly property bool hostIsBare:
        parts.host !== "" && domain !== "" && parts.host === domain
    // Color rule: values present in the URL render bright; only absent
    // or implied values (none, implicit default port, empty path) dim.
    readonly property string portValue: {
        if (parts.port !== -1)
            return String(parts.port)
        if (parts.scheme === "https://")
            return "443"
        if (parts.scheme === "http://")
            return "80"
        return qsTr("none")
    }
    readonly property bool queryAbsent:
        parts.query === null || parts.query === ""
    readonly property bool fragmentAbsent:
        parts.fragment === null || parts.fragment === ""

    readonly property var rows: [
        { label: qsTr("scheme"), value: dissection.parts.scheme,
          dim: dissection.parts.scheme === "" },
        { label: qsTr("host"),
          value: dissection.hostIsBare
                 ? qsTr("none") : dissection.hostPrefix,
          dim: dissection.hostIsBare },
        { label: qsTr("domain"), value: dissection.domain,
          dim: dissection.domain === "" },
        { label: qsTr("port"), value: dissection.portValue,
          dim: dissection.parts.port === -1 },
        { label: qsTr("path"), value: dissection.parts.path,
          dim: dissection.parts.path === "" },
        { label: qsTr("query"),
          value: dissection.queryAbsent ? qsTr("none")
                                        : "?" + dissection.parts.query,
          dim: dissection.queryAbsent },
        { label: qsTr("fragment"),
          value: dissection.fragmentAbsent ? qsTr("none")
                                           : dissection.parts.fragment,
          dim: dissection.fragmentAbsent }
    ]

    readonly property int fontPx: metrics.px(11)
    readonly property int rowHeight: metrics.px(16)
    readonly property int rowGap: metrics.px(14) // common label/value gutter
    readonly property int minLabelCol: metrics.px(56)
    readonly property int labelCol: computeLabelCol(rows, anatomyFont, minLabelCol)
    readonly property int rowPad: 0   // the drawer's frame is the padding
    // Content width when the parent gives us the drawer's inner width —
    // the table fills the drawer horizontally (no void).
    readonly property real contentWidth: width - 2 * rowPad

    readonly property real collapsedWidth: handle.implicitWidth
    implicitWidth: expanded ? 2 * rowPad + labelCol + rowGap + metrics.px(340) : collapsedWidth
    implicitHeight: content.implicitHeight

    FontMetrics {
        id: anatomyFont
        font.family: "JetBrains Mono"
        font.pixelSize: dissection.fontPx
    }

    function computeLabelCol(entries: var, fontMetrics: var, minimum: int): int {
        let widest = minimum
        for (const entry of entries)
            widest = Math.max(widest, fontMetrics.advanceWidth(entry.label))
        return Math.ceil(widest)
    }

    function handleFill(isPressed: bool, isHovered: bool): color {
        return isPressed ? Qt.rgba(1, 1, 1, .16) : (isHovered ? Qt.rgba(1, 1, 1, .08) : "transparent")
    }

    Column {
        id: content
        width: dissection.width
        spacing: dissection.metrics.px(8)

        Column {
            objectName: "anatomy-rows"
            visible: dissection.expanded
            x: dissection.rowPad
            spacing: dissection.metrics.px(2)

            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr("URL anatomy: scheme %1, host %2, domain %3, "
                                 + "port %4, path %5, query %6, fragment %7")
                              .arg(dissection.parts.scheme)
                              .arg(dissection.rows[1].value)
                              .arg(dissection.domain !== "" ? dissection.domain
                                                            : qsTr("unknown"))
                              .arg(dissection.portValue)
                              .arg(dissection.parts.path)
                              .arg(dissection.rows[5].value)
                              .arg(dissection.rows[6].value)

            Repeater {
                model: dissection.rows

                Row {
                    id: row

                    required property var modelData

                    spacing: dissection.rowGap

                    Text {
                        width: dissection.labelCol
                        height: dissection.rowHeight
                        text: row.modelData.label
                        color: "#b0b4b8"
                        font: anatomyFont.font
                        horizontalAlignment: Text.AlignRight
                        verticalAlignment: Text.AlignVCenter
                    }

                    Text {
                        width: Math.max(0, dissection.contentWidth - dissection.labelCol
                                        - dissection.rowGap)
                        height: dissection.rowHeight
                        text: row.modelData.value !== ""
                              ? row.modelData.value : "—"
                        color: row.modelData.dim ? "#a1a6ac" : "#f2f4f6"
                        font: anatomyFont.font
                        horizontalAlignment: Text.AlignLeft
                        elide: Text.ElideMiddle
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }

        Rectangle {
            id: handle
            objectName: "anatomy-handle"

            readonly property int padding: dissection.metrics.px(4)
            implicitHeight: label.implicitHeight + 2 * padding
            implicitWidth: 2 * padding + label.implicitWidth + handleContent.spacing + iconSlot.width
            width: Math.min(implicitWidth, dissection.width)
            height: implicitHeight
            anchors.horizontalCenter: parent.horizontalCenter
            radius: dissection.metrics.length(6)
            color: dissection.handleFill(mouse.pressed, mouse.containsMouse)

            Accessible.role: Accessible.Button
            Accessible.name: label.text
            Accessible.checkable: true
            Accessible.checked: dissection.expanded
            Accessible.onPressAction: dissection.toggleRequested()

            Row {
                id: handleContent
                anchors.fill: parent
                anchors.margins: handle.padding
                spacing: dissection.metrics.px(6)

                Text {
                    id: label
                    anchors.verticalCenter: iconSlot.verticalCenter
                    width: Math.max(0, handleContent.width - handleContent.spacing - iconSlot.width)
                    text: qsTr("URL details")
                    font.family: "Inter"
                    font.pixelSize: dissection.metrics.px(11)
                    color: mouse.containsMouse ? "#f2f4f6" : "#c9ccd0"
                    elide: Text.ElideRight
                }

                Item {
                    id: iconSlot
                    width: height
                    height: handleContent.height

                    Shape {
                        id: chevron
                        anchors.centerIn: parent
                        width: dissection.metrics.length(8)
                        height: dissection.metrics.length(4)
                        ShapePath {
                            fillColor: "transparent"
                            strokeColor: label.color
                            strokeWidth: dissection.metrics.length(1.25)
                            capStyle: ShapePath.RoundCap
                            joinStyle: ShapePath.RoundJoin
                            startX: 0
                            startY: dissection.expanded ? chevron.height : 0
                            PathLine { x: chevron.width / 2; y: dissection.expanded ? 0 : chevron.height }
                            PathLine { x: chevron.width; y: dissection.expanded ? chevron.height : 0 }
                        }
                    }
                }
            }

            MouseArea {
                id: mouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: dissection.toggleRequested()
            }
        }
    }
}
