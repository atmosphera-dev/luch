import QtQuick
import XdgIcon
import "decompose.js" as Decompose

Item {
    id: footer
    required property PickerMetrics metrics

    property color accent
    property color textStrong
    property color textFaint

    // The one URL the footer knows: a flat string, decomposed here
    // (QML-owned render function; C++ stops pre-decomposing).
    property string presentedUrl: ""
    // Detect verdict for the presented URL: "" | "amber" | "red"
    property string verdict: ""

    readonly property var parts: Decompose.decompose(presentedUrl)

    readonly property int dotSize: metrics.px(6)
    readonly property int dotGap: metrics.px(8)

    readonly property int copyGlyphSize: metrics.px(16)
    readonly property int copyPadding: metrics.px(5)
    readonly property int copyGap: metrics.px(8) + copyPadding
    readonly property int fontPx: metrics.px(13)

    // The leading verdict indicator shifts the URL right so the dot
    // sits INSIDE the panel's content frame, not in its padding.
    readonly property int dotShift: verdict !== "" ? dotSize + dotGap : 0

    readonly property font urlFont: Qt.font({ family: "JetBrains Mono", pixelSize: fontPx })
    readonly property real naturalMiddleWidth: Math.ceil(intrinsicMiddle.advanceWidth)
    readonly property real naturalWidth: schemeText.implicitWidth
        + hostText.implicitWidth + naturalMiddleWidth
        + tailText.implicitWidth + copyControl.width + copyGap + 1

    // Stub line with the whole middle behind the marker — the degenerate
    // fallback, and the yardstick for when wrapping is unavoidable.
    readonly property real stubWidth: naturalWidth
        - naturalMiddleWidth + (parts.middle === "" ? 0 : Math.ceil(ellipsisWidth.advanceWidth))

    TextMetrics {
        id: ellipsisWidth
        font: footer.urlFont
        text: "…"
    }

    // Face sizing measures the original glyphs without reading any of the
    // constrained line's state. Elision consumes the width, never supplies it.
    TextMetrics {
        id: intrinsicMiddle
        font: footer.urlFont
        text: footer.parts.middle
    }

    TextMetrics {
        id: middleMetrics
        font: footer.urlFont
        text: footer.parts.middle
        elide: Text.ElideMiddle
        elideWidth: Math.floor(Math.max(0, footer.midAvail))
    }

    readonly property real textAvailWidth:
        width - copyControl.width - copyGap - dotShift

    // Room left for the middle once scheme, host and tail (never
    // truncated) have taken theirs.
    readonly property real midAvail: textAvailWidth
        - schemeText.implicitWidth - hostText.implicitWidth
        - tailText.implicitWidth

    property bool widthCapped: false

    readonly property bool overflow: naturalWidth + dotShift > width
    readonly property bool wrapping: widthCapped && stubWidth + dotShift > width
    // The container pushed back: elide the middle — only as much as
    // needed to fit, leaving the same inline ellipsis as the anatomy.
    readonly property bool collapsed: overflow && !wrapping

    implicitHeight: Math.max(segFlow.height, copyControl.height)

    Accessible.role: Accessible.StaticText
    // The full untruncated presented URL (segments render with elision;
    // AT users get the whole thing).
    Accessible.name: footer.presentedUrl

    signal copyRequested()

    Flow {
        id: segFlow

        Accessible.ignored: true // announced via the parent's name

        x: footer.dotShift
        anchors.verticalCenter: parent.verticalCenter
        // Overflow modes fill the container exactly; the full line gets
        // 1px of slack so rounding never wraps the tail onto a new row.
        width: footer.overflow
               ? footer.textAvailWidth
               : footer.naturalWidth - copyControl.width - footer.copyGap + 1
        spacing: 0

        Text {
            id: schemeText

            text: footer.parts.scheme
            visible: footer.parts.scheme !== ""
            color: footer.textFaint
            font: footer.urlFont
        }

        Text {
            id: hostText

            text: footer.parts.hostOrDir
            visible: footer.parts.hostOrDir !== ""
            color: footer.textStrong
            font: footer.urlFont
            width: footer.wrapping
                   ? Math.min(implicitWidth, segFlow.width)
                   : implicitWidth
            wrapMode: footer.wrapping ? Text.WrapAnywhere : Text.NoWrap
        }

        Text {
            id: midText

            // Size from the elided glyph run rather than its budget, so the
            // next segment follows directly even with fractional advances.
            text: footer.collapsed ? middleMetrics.elidedText : footer.parts.middle
            visible: footer.parts.middle !== ""
            color: footer.textFaint
            font: footer.urlFont
            width: footer.wrapping
                   ? Math.min(implicitWidth, segFlow.width)
                   : implicitWidth
            wrapMode: footer.wrapping ? Text.WrapAnywhere : Text.NoWrap
        }

        Text {
            id: tailText

            text: footer.parts.tail
            visible: footer.parts.tail !== ""
            color: footer.textFaint
            font: footer.urlFont
            width: footer.wrapping
                   ? Math.min(implicitWidth, segFlow.width)
                   : implicitWidth
            wrapMode: footer.wrapping ? Text.WrapAnywhere : Text.NoWrap
        }
    }

    // verdict dot — the Detect verdict that applies to the presented
    // URL, a LEADING indicator left of the URL (per the mock)
    Rectangle {
        id: verdictDot

        visible: footer.verdict !== ""
        Accessible.ignored: footer.verdict === ""
        width: footer.dotSize
        height: footer.dotSize
        radius: footer.dotSize / 2
        anchors.right: segFlow.left
        anchors.rightMargin: footer.dotGap
        anchors.verticalCenter: parent.verticalCenter
        color: footer.verdict === "red" ? "#f87171" : "#fbbf24"

        SequentialAnimation on opacity {
            running: footer.verdict === "red"
            loops: Animation.Infinite
            NumberAnimation { from: 1.0; to: 0.35; duration: 500 }
            NumberAnimation { from: 0.35; to: 1.0; duration: 500 }
        }

        Accessible.role: Accessible.Indicator
        Accessible.name: footer.verdict === "red"
                         ? qsTr("dangerous")
                         : qsTr("flagged")
    }

    Item {
        id: copyControl

        // The glyph shares the URL's content edge; the padded interaction
        // surface extends around it into the surrounding face padding.
        width: footer.copyGlyphSize
        height: footer.copyGlyphSize + 2 * footer.copyPadding
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Copy target")
        Accessible.onPressAction: footer.copyRequested()

        XdgIcon {
            id: copyIcon

            name: "edit-copy-symbolic"
            size: footer.copyGlyphSize
        }

        Rectangle {
            anchors.fill: copyMouse
            radius: footer.metrics.length(8)
            color: copyMouse.pressed ? Qt.alpha(footer.accent, 0.3)
                 : copyMouse.containsMouse ? "#26f2f4f6"
                 : "transparent"
        }

        Image {
            anchors.centerIn: parent
            width: footer.copyGlyphSize
            height: footer.copyGlyphSize
            source: copyIcon.path
            visible: copyIcon.found
            smooth: true
            mipmap: true
        }

        Item {
            anchors.centerIn: parent
            width: footer.metrics.px(15)
            height: footer.metrics.px(17)
            visible: !copyIcon.found

            property color glyphColor: copyMouse.pressed
                ? footer.accent
                : copyMouse.containsMouse ? footer.textStrong
                : footer.textFaint

            Rectangle {
                x: 0
                y: footer.metrics.px(4)
                width: footer.metrics.px(10)
                height: footer.metrics.px(12)
                radius: footer.metrics.length(2)
                color: "transparent"
                border.width: footer.metrics.length(1.5)
                border.color: Qt.alpha(parent.glyphColor, 0.45)
            }

            Rectangle {
                x: footer.metrics.px(4)
                y: 0
                width: footer.metrics.px(10)
                height: footer.metrics.px(12)
                radius: footer.metrics.length(2)
                color: "transparent"
                border.width: footer.metrics.length(1.5)
                border.color: parent.glyphColor
            }
        }

        MouseArea {
            id: copyMouse

            anchors.fill: parent
            anchors.leftMargin: -footer.copyPadding
            anchors.rightMargin: -footer.copyPadding
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            onClicked: footer.copyRequested()
        }
    }
}
