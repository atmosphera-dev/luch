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

    // [{id, title, phase, inet, enabled, loaded}] in chain order
    property var roster: []
    // current payload trace entries [{plugin, iteration, data}]
    property var trace: []
    // ids dispatched with no slice landed yet (async stages)
    property var dispatched: ({})

    readonly property var chain: roster.filter(
        function (plugin) { return plugin.loaded === true })

    readonly property real lightSize: 12
    readonly property real labelGap: 5
    readonly property int fontPx: 9
    // Conservative natural slot width — used for implicit sizing when
    // the parent lets us choose our own width.
    readonly property real slotMin: 96

    // Clusters spread evenly across the given width (equal slots); the
    // implicit width covers every slot at its natural minimum.
    // TEMP DEBUG (font comparison iteration, removed before commit):
    // Tabler letterform icons below the labels for side-by-side
    // comparison against the picker's bundled fonts.
    readonly property int debugIconSize: 14

    implicitWidth: chain.length * slotMin
    implicitHeight: clusterRow.implicitHeight + debugRow.height + 4


    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Plugin lights")

    function reset() {
        dispatched = {}
    }

    // Parent passes dispatch events through; the component stays
    // unaware of where they come from.
    function noteDispatch(id) {
        const next = Object.assign({}, dispatched)
        next[id] = true
        dispatched = next
    }

    // Per-plugin resting state — the stage's outcome across ALL its
    // trace entries (a fixpoint's last entry is always the noop; the
    // resting color reflects whether the stage ever changed or found
    // anything).
    function stateFor(id) {
        const entries = trace.filter(
            function (entry) { return entry.plugin === id })
        if (entries.length === 0)
            return dispatched[id] ? "shimmer" : "dim"
        let changed = false
        let verdict = ""
        for (let i = 0; i < entries.length; i++) {
            const data = entries[i].data || {}
            const v = data.verdict !== undefined
                      && data.verdict !== null
                      ? String(data.verdict).toLowerCase() : ""
            if (v === "malicious" || v === "dangerous"
                    || v === "phishing")
                return "red" // unmissable
            if (v !== "")
                verdict = v
            if (data.url !== undefined && data.url !== "")
                changed = true
            if ((data.strippedCount || 0) > 0)
                changed = true
            if (data.debounced === true || data.shortener === true)
                changed = true
        }
        if (verdict !== "" || changed)
            return "amber"
        return "green"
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

    Row {
        id: clusterRow

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top

        Repeater {
            id: clusterRepeater

            model: lightsStrip.chain

            Item {
                id: cluster

                required property var modelData
                readonly property string pluginId: modelData.id
                readonly property string lightState:
                    lightsStrip.stateFor(pluginId)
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
                    if (entryCount > lastSeen && lastSeen >= 0) {
                        pulseAnimation.restart()
                        const next = Object.assign(
                            {}, lightsStrip.dispatched)
                        delete next[pluginId]
                        lightsStrip.dispatched = next
                    }
                    lastSeen = entryCount
                }

                width: clusterRow.width / (clusterRepeater.count || 1)
                height: lightRow.height + labelText.height

                Item {
                    id: lightRow

                    anchors.horizontalCenter: parent.horizontalCenter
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
                        color: Qt.alpha(lightRow.baseColor, 0.22)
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
                        blurMax: 10
                        blurMultiplier: 0
                        opacity: gel.opacity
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
                        border.width: 1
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

                        SequentialAnimation {
                            running:
                                cluster.lightState === "shimmer"
                            loops: Animation.Infinite
                            NumberAnimation {
                                target: gel
                                property: "opacity"
                                from: 1.0
                                to: 0.3
                                duration: 450
                            }
                            NumberAnimation {
                                target: gel
                                property: "opacity"
                                to: 1.0
                                duration: 450
                            }
                        }
                    }
                }

                Text {
                    id: labelText

                    anchors.top: lightRow.bottom
                    anchors.topMargin: lightsStrip.labelGap
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: cluster.modelData.title
                    color: cluster.lightState === "dim"
                           || cluster.lightState === "shimmer"
                           ? "#94a3b8" : "#cbd5e1"
                    font.family: "Inter"
                    font.pixelSize: lightsStrip.fontPx
                }

                Accessible.role: Accessible.Indicator
                Accessible.name: cluster.modelData.title + " — "
                                 + lightsStrip.nameFor(cluster.lightState)
                                 + (cluster.modelData.inet === true
                                    ? qsTr(" (online)") : "")
            }
        }
    }

    // TEMP DEBUG (font comparison iteration, removed before commit) —
    // Tabler letterform icons below the labels for side-by-side
    // comparison against the picker's bundled fonts.
    Row {
        id: debugRow

        anchors.top: clusterRow.bottom
        anchors.topMargin: 4
        anchors.horizontalCenter: parent.horizontalCenter
        height: lightsStrip.debugIconSize
        spacing: 6

        Repeater {
            model: ["letter-a", "letter-b", "letter-c", "letter-t",
                    "letter-x", "square-letter-a", "square-letter-b",
                    "file-type-txt", "toml"]

            Image {
                required property string modelData
                width: lightsStrip.debugIconSize
                height: lightsStrip.debugIconSize
                sourceSize: Qt.size(width * 2, height * 2)
                source: "file:///home/tester/tabler-debug/"
                        + modelData + ".svg"
            }
        }
    }

}
