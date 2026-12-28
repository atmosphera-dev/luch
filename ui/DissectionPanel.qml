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
    readonly property string domainKey:
        parts.host !== "" ? domainParser.eTLDPlusOne(parts.host) : ""
    readonly property string hostKey:
        parts.host !== "" ? domainParser.normalizeDomain(parts.host) : ""
    readonly property var hostSplit: splitHost(parts.host, hostKey, domainKey)
    readonly property string domain: hostSplit.domain
    // Subdomain prefix of the eTLD+1 - "debounce." for
    // debounce.example.com; "" when the host IS the bare domain.
    readonly property string hostPrefix: hostSplit.prefix
    readonly property bool hostIsBare: domainKey !== "" && hostKey === domainKey

    // Where to cut is decided on the normalized names; what is shown keeps
    // the URL's spelling, so a Unicode host stays readable.
    function splitHost(host: string, normalizedHost: string, normalizedDomain: string): var {
        if (normalizedDomain === "")
            return { prefix: "", domain: "" }
        if (normalizedHost !== normalizedDomain && !normalizedHost.endsWith("." + normalizedDomain))
            return { prefix: "", domain: normalizedDomain }
        // IDNA reads these three wide characters as dots too.
        let labels = host.split(/[.\u3002\uff0e\uff61]/)
        while (labels.length > 1 && labels[labels.length - 1] === "")
            labels.pop()
        const normalizedLabels = normalizedHost.split(".")
        if (labels.length !== normalizedLabels.length)
            labels = normalizedLabels
        const cut = labels.length - normalizedDomain.split(".").length
        return {
            prefix: cut > 0 ? labels.slice(0, cut).join(".") + "." : "",
            domain: labels.slice(cut).join(".")
        }
    }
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
    readonly property int rowSpacing: metrics.px(2)
    readonly property int minLabelCol: metrics.px(56)
    readonly property int labelCol: computeLabelCol(rows, anatomyFont, minLabelCol)
    readonly property int rowPad: 0   // the drawer's frame is the padding
    // Content width when the parent gives us the drawer's inner width —
    // the table fills the drawer horizontally (no void).
    readonly property real contentWidth: width - 2 * rowPad

    readonly property int handleWidth: metrics.px(36)
    readonly property int handleHeight: metrics.px(22)
    implicitWidth: 2 * rowPad + labelCol + rowGap + metrics.px(340)
    implicitHeight: content.implicitHeight
    // The height with the rows, also while they are hidden.
    readonly property real openHeight: rows.length * rowHeight + (rows.length - 1) * rowSpacing
                                       + content.spacing + handleHeight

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
        return isPressed ? Qt.rgba(1, 1, 1, .05) : (isHovered ? Qt.rgba(1, 1, 1, .10) : "transparent")
    }

    function chevronColor(isPressed: bool, isHovered: bool): color {
        return (isPressed || isHovered) ? "#f2f4f6" : "#a3a6ab"
    }

    Column {
        id: content
        width: dissection.width
        spacing: dissection.metrics.px(6)

        Column {
            objectName: "anatomy-rows"
            visible: dissection.expanded
            x: dissection.rowPad
            spacing: dissection.rowSpacing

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

        Item {
            id: handleHit
            objectName: "anatomy-handle"

            width: dissection.expanded ? handle.width : dissection.width
            height: dissection.handleHeight
            anchors.horizontalCenter: parent.horizontalCenter

            Accessible.role: Accessible.Button
            Accessible.name: dissection.expanded ? qsTr("Hide URL details") : qsTr("Show URL details")
            Accessible.checkable: true
            Accessible.checked: dissection.expanded
            Accessible.onPressAction: dissection.toggleRequested()

            Rectangle {
                id: handle
                objectName: "anatomy-handle-capsule"
                anchors.centerIn: parent
                width: dissection.handleWidth
                height: dissection.handleHeight
                radius: height / 2
                color: dissection.handleFill(mouse.pressed, mouse.containsMouse)

                Shape {
                    id: chevron
                    objectName: "anatomy-handle-chevron"
                    anchors.centerIn: parent
                    anchors.alignWhenCentered: false
                    width: dissection.metrics.length(20)
                    height: dissection.metrics.length(5.5)
                    rotation: dissection.expanded ? 180 : 0

                    ShapePath {
                        id: chevronPath
                        fillColor: "transparent"
                        strokeColor: dissection.chevronColor(mouse.pressed, mouse.containsMouse)
                        strokeWidth: dissection.metrics.length(1.5)
                        capStyle: ShapePath.RoundCap
                        joinStyle: ShapePath.RoundJoin
                        // Include the round stroke in the centered glyph box.
                        startX: strokeWidth / 2
                        startY: strokeWidth / 2
                        PathLine { x: chevron.width / 2; y: chevron.height - chevronPath.strokeWidth / 2 }
                        PathLine { x: chevron.width - chevronPath.strokeWidth / 2; y: chevronPath.startY }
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
