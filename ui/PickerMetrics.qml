import QtQuick

QtObject {
    readonly property real factor: 1.10

    // Logical pixels: round layout, fonts and raster requests, but retain
    // subpixel lengths for the shared outline and painted detail.
    function px(base: real): int { return Math.round(length(base)) }
    function length(base: real): real { return base * factor }

    readonly property int browserCellWidth: px(104)
    readonly property int browserCellHeight: px(92)
    readonly property int browserRowClearance: px(32)
    readonly property int drawerContactAllowance: px(3)
    readonly property real faceRadius: length(12)
    readonly property real drawerRadius: length(10)
    readonly property real joinRadius: length(2.5)
    readonly property real railRadius: length(5)
}
