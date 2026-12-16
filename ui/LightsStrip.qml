pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects

// Top subpanel: one cluster (label + light) per chain plugin, laid out
// in chain order. Light vocabulary: dim = queued, shimmer = dispatched
// (working, no slice yet), green = noop, amber = found/changed,
// red = dangerous. Trace-driven bulbs — every trace entry landing is a
// pulse; the resting color is the final entry's outcome. Inet plugins
// carry an "online" marker.
//
// Inputs only (component never reaches into parents): the parent wires
// the roster, the current trace, and dispatch events.
Item {
    id: lightsStrip
    required property PickerMetrics metrics

    // [{id, title, phase, inet, enabled, loaded}] in chain order
    property var roster: []
    // current payload trace entries [{plugin, iteration, data}]
    property var trace: []
    // Active async stage of the currently selected target, if any.
    property string processing: ""
    property real maximumWidth: Number.POSITIVE_INFINITY

    readonly property var chain: roster.filter(
        function (plugin) { return plugin.loaded === true })
    readonly property bool hasStages: chain.length > 0

    readonly property int lightSize: metrics.px(9)
    readonly property int labelGap: metrics.px(7)
    readonly property int fontPx: metrics.px(11)
    readonly property real maxLabelWidth: Math.max(0,
        Math.floor((maximumWidth - (clusterGrid.columns - 1) * clusterGrid.columnSpacing) / clusterGrid.columns)
        - lightSize - labelGap)

    implicitWidth: clusterGrid.implicitWidth
    implicitHeight: clusterGrid.implicitHeight

    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Plugin lights")

    function crownColumns(count: int): int {
        return Math.max(1, Math.min(3, count))
    }

    // Per-plugin resting state — the stage's outcome across ALL its
    // trace entries (a fixpoint's last entry is always the noop; the
    // resting color reflects whether the stage ever changed or found
    // anything).
    function stateFor(id) {
        const entries = trace.filter(
            function (entry) { return entry.plugin === id })
        let changed = false
        let verdict = ""
        for (let i = 0; i < entries.length; i++) {
            const data = entries[i].data || {}
            const v = data.verdict !== undefined
                      && data.verdict !== null
                      ? String(data.verdict).toLowerCase() : ""
            if (v === "malicious" || v === "dangerous"
                    || v === "phishing")
                return "red" // unmissable even while another hop processes
            if (v !== "")
                verdict = v
            if (data.url !== undefined && data.url !== "")
                changed = true
            if ((data.strippedCount || 0) > 0)
                changed = true
            if (data.debounced === true || data.shortener === true)
                changed = true
        }
        if (processing === id)
            return "shimmer"
        if (entries.length === 0)
            return "dim"
        if (verdict !== "" || changed)
            return "amber"
        return "green"
    }

    function effectiveGlow(state, level) {
        return state === "shimmer" ? level : 1.0
    }

    function colorFor(state) {
        // Gel marbles, luma-matched across the vocabulary (HSL
        // s=1.0, l=0.59 — green's luminance) so no color reads dirty
        // against the frosted drawer.
        if (state === "red")
            return Qt.hsla(0.98, 1.0, 0.59, 1.0)
        if (state === "amber")
            return Qt.hsla(0.09, 1.0, 0.59, 1.0)
        if (state === "green")
            return "#30ff85" // == hsl(0.40, 1.0, 0.59) — the reference
        return "#3394a3b8" // dim
    }

    function nameFor(state) {
        if (state === "red")
            return qsTr("dangerous")
        if (state === "amber")
            return qsTr("found or changed")
        if (state === "green")
            return qsTr("clean")
        if (state === "shimmer")
            return qsTr("working")
        return qsTr("queued")
    }

    Grid {
        id: clusterGrid

        anchors.horizontalCenter: parent.horizontalCenter
        columns: lightsStrip.crownColumns(lightsStrip.chain.length)
        columnSpacing: lightsStrip.metrics.px(20)
        rowSpacing: lightsStrip.metrics.px(2)
        horizontalItemAlignment: Grid.AlignHCenter

        Repeater {
            model: lightsStrip.chain

            delegate: Row {
                id: cluster

                required property var modelData
                readonly property string pluginId: modelData.id
                readonly property string lightState:
                    lightsStrip.stateFor(pluginId)
                // Glow level: 1 when lit and steady; while the plugin
                // is processing (shimmer) the glow breathes 0→1→0.
                property real glowLevel: 1.0
                // trace-driven bulb: a new entry pulses the light
                property int lastSeen: 0
                readonly property int entryCount: {
                    let n = 0
                    const trace = lightsStrip.trace
                    for (let i = 0; i < trace.length; i++)
                        if (trace[i].plugin === pluginId)
                            n++
                    return n
                }

                onEntryCountChanged: {
                    if (entryCount > lastSeen && lastSeen >= 0)
                        pulseAnimation.restart()
                    lastSeen = entryCount
                }

                spacing: lightsStrip.labelGap

                Item {
                    id: lightRow

                    anchors.verticalCenter: parent.verticalCenter
                    width: lightsStrip.lightSize
                    height: lightsStrip.lightSize

                    readonly property color baseColor:
                        lightsStrip.colorFor(cluster.lightState)

                    // The faintest glow: an LED just lit — a whisper
                    // of color bleed, a couple of pixels at most. An
                    // unlit (dim) light emits nothing.
                    Rectangle {
                        id: bloom

                        anchors.centerIn: parent
                        width: parent.width * 1.1
                        height: parent.height * 1.1
                        radius: width / 2
                        // Processing breathes in a bright working
                        // white-blue (grey-on-grey would be invisible);
                        // steady lights glow in their own state color.
                        color: cluster.lightState === "shimmer"
                               ? Qt.alpha("#dfe7ee", 0.3)
                               : Qt.alpha(lightRow.baseColor, 0.22)
                        visible: false // render source only
                    }

                    MultiEffect {
                        anchors.centerIn: parent
                        width: parent.width * 1.5
                        height: parent.height * 1.5
                        visible: cluster.lightState !== "dim"
                        source: bloom
                        blurEnabled: true
                        blur: 1.0
                        blurMax: lightsStrip.metrics.px(10)
                        blurMultiplier: 0
                        opacity: gel.opacity * lightsStrip.effectiveGlow(cluster.lightState, cluster.glowLevel)
                    }

                    // The marble: dissected from the Panther reference
                    // (design/examples/macosx_aqua_panther_traffic_lights.png)
                    // — DEEP saturated top, inner glow building to the
                    // brightest point at the bottom, a near-white
                    // specular line at the very top edge, dark contact
                    // rim. Lit from below, not from above. Translucent
                    // so the frosted drawer shows through.
                    Rectangle {
                        id: gel

                        anchors.fill: parent
                        radius: width / 2
                        antialiasing: true
                        gradient: Gradient {
                            GradientStop {
                                position: 0.0
                                color: Qt.alpha(
                                    Qt.lighter(lightRow.baseColor, 2.0),
                                    0.65)
                            }
                            GradientStop {
                                position: 0.3
                                color: Qt.alpha(
                                    Qt.darker(lightRow.baseColor, 1.7),
                                    0.65)
                            }
                            GradientStop {
                                position: 0.6
                                color: Qt.alpha(lightRow.baseColor, 0.65)
                            }
                            GradientStop {
                                position: 1.0
                                color: Qt.alpha(
                                    Qt.lighter(lightRow.baseColor, 1.6),
                                    0.65)
                            }
                        }
                        border.width: lightsStrip.metrics.px(1)
                        border.color: Qt.alpha(Qt.darker(lightRow.baseColor, 2.0), 0.75)

                        Rectangle {
                            anchors.horizontalCenter:
                                parent.horizontalCenter
                            y: parent.height * 0.05
                            width: parent.width * 0.5
                            height: parent.height * 0.32
                            radius: width / 2
                            gradient: Gradient {
                                GradientStop {
                                    position: 0.0
                                    color: "#a0ffffff"
                                }
                                GradientStop {
                                    position: 1.0
                                    color: "#00ffffff"
                                }
                            }
                        }

                        SequentialAnimation {
                            id: pulseAnimation

                            loops: 1
                            NumberAnimation {
                                target: gel
                                property: "opacity"
                                from: 1.0
                                to: 0.2
                                duration: 90
                            }
                            NumberAnimation {
                                target: gel
                                property: "opacity"
                                to: 1.0
                                duration: 160
                            }
                        }

                        // Processing: the glow breathes — off → full →
                        // off, smooth ramp. The bead stays steady.
                        SequentialAnimation {
                            running:
                                cluster.lightState === "shimmer"
                            loops: Animation.Infinite
                            NumberAnimation {
                                target: cluster
                                property: "glowLevel"
                                from: 0.0
                                to: 1.0
                                duration: 550
                                easing.type: Easing.InOutSine
                            }
                            NumberAnimation {
                                target: cluster
                                property: "glowLevel"
                                to: 0.0
                                duration: 550
                                easing.type: Easing.InOutSine
                            }
                        }
                    }
                }

                Text {
                    id: labelText

                    anchors.verticalCenter: parent.verticalCenter
                    text: String(cluster.modelData.title)
                    color: cluster.lightState === "dim"
                           || cluster.lightState === "shimmer"
                           ? "#9a9da2" : "#c9ccd0"
                    font.family: "Inter"
                    font.pixelSize: lightsStrip.fontPx
                    width: Math.min(implicitWidth, lightsStrip.maxLabelWidth)
                    elide: Text.ElideRight
                }

                Accessible.role: Accessible.Indicator
                Accessible.name: cluster.modelData.title + " — "
                                 + lightsStrip.nameFor(cluster.lightState)
                                 + (cluster.modelData.inet === true
                                    ? qsTr(" (online)") : "")
            }
        }
    }
}
