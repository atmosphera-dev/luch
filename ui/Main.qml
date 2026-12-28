pragma ComponentBehavior: Bound

import QtQuick

Window {
    id: root

    title: qsTr("Luch")
    visible: false
    color: "transparent"

    PickerMetrics { id: pickerMetrics }

    readonly property int edgePad: pickerMetrics.px(8)
    readonly property int contentPad: pickerMetrics.px(14)
    readonly property int spineInset: pickerMetrics.px(18)
    readonly property int drawerPad: pickerMetrics.px(12)
    readonly property int crownPadH: pickerMetrics.px(16)
    readonly property int crownPadV: pickerMetrics.px(6)
    readonly property int rowSpacing: pickerMetrics.px(8)
    readonly property real widthCap: Math.floor(Math.min(.8 * Screen.width,
                                      Screen.width - 2 * (history.implicitWidth + edgePad)))
    readonly property int rowWidth: browserView.count > 0
        ? browserView.count * pickerMetrics.browserCellWidth + (browserView.count - 1) * rowSpacing : 0
    readonly property int faceWidth: Math.ceil(Math.min(widthCap, 2 * contentPad
        + Math.max(pickerMetrics.px(192), rowWidth + pickerMetrics.browserRowClearance,
                    footer.naturalWidth + footer.dotShift)))
    readonly property bool queued: queue.count > 1
    readonly property bool lightsShown: lights.hasStages
    readonly property var drawerSettings: settings
    // The state asked for in this session when it could not be saved, else undefined.
    property var unsavedAnatomy: undefined
    Connections {
        target: root.drawerSettings
        function onShowDissectionChanged() {
            if (root.drawerSettings.showDissection === root.unsavedAnatomy)
                root.unsavedAnatomy = undefined
        }
    }
    readonly property bool anatomyExpanded: (unsavedAnatomy ?? drawerSettings.showDissection)
                                            || (redVerdict && !redDissectionDismissed)
    readonly property int drawerInset: Math.round(faceWidth * .105)
    readonly property real sideReserve: history.implicitWidth + edgePad
    // Windows shows the last picture at the new place of a window until the next one is
    // drawn. With room for the open details from the start, the window stays where it is.
    readonly property real detailsRoom: backgroundEffect.trimsWindow ? anatomyDrawer.openHeight : 0
    readonly property real verticalReserve: Math.max(lightsDrawer.height, anatomyDrawer.height, detailsRoom) + edgePad
    width: faceWidth + 2 * sideReserve
    height: mainFace.height + 2 * verticalReserve

    readonly property color accent: "#00e5ff"
    readonly property color textStrong: "#f2f4f6"
    readonly property color textSoft: "#e1e0df"
    readonly property color textFaint: "#b4b4b3"

    property int selectedIndex: 0
    readonly property string targetIdentity: queue.currentIdentity
    property var launchErrors: ({})
    readonly property string launchError: launchErrors[targetIdentity] ?? ""
    property var variants: []
    property var historyByTarget: ({})
    property int selectedVariant: 0
    property var payloadTrace: []
    property string worstVerdict: ""
    property string verdictSource: ""
    property bool redDissectionDismissed: false
    readonly property bool redVerdict: worstVerdict === "red"
    readonly property string presentedUrl: variants[selectedVariant]?.url ?? queue.currentRaw

    function toggleAnatomy() {
        const next = !anatomyExpanded
        redDissectionDismissed = !next && redVerdict
        drawerSettings.showDissection = next
        // A failed save leaves the old value in place.
        unsavedAnatomy = drawerSettings.showDissection === next ? undefined : next
    }

    function selectVariant(index: int) {
        if (index < 0 || index >= variants.length)
            return
        selectedVariant = index
        historyByTarget[targetIdentity] = { count: variants.length, index: index }
    }

    function refreshFromPayload() {
        const payload = queue.currentPayload
        const list = []
        const seen = new Set()
        const original = payload.original?.url
        if (original) {
            list.push({ url: String(original), label: qsTr("Original URL") })
            seen.add(String(original))
        }
        payloadTrace = payload.trace ?? []
        for (const entry of payloadTrace) {
            const url = entry.data?.url ? String(entry.data.url) : ""
            if (url !== "" && !seen.has(url)) {
                seen.add(url)
                const plugin = pluginRoster.find(item => item.id === entry.plugin)
                list.push({ url: url, label: plugin?.title ?? entry.plugin })
            }
        }
        const previous = historyByTarget[targetIdentity]
        variants = list
        if (list.length > 0)
            selectVariant(!previous || list.length > previous.count
                          ? list.length - 1 : previous.index)
        else
            selectedVariant = 0

        worstVerdict = ""
        verdictSource = ""
        for (const item of (payload.detected ?? [])) {
            const verdict = String(item.verdict ?? "").toLowerCase()
            if (verdict === "") continue
            if (["malicious", "dangerous", "phishing"].includes(verdict)) {
                worstVerdict = "red"
                verdictSource = String(item.source ?? "")
                break
            }
            if (worstVerdict === "") {
                worstVerdict = "amber"
                verdictSource = String(item.source ?? "")
            }
        }
    }

    function setLaunchError(identity, message: string) {
        const next = Object.assign({}, launchErrors)
        if (message === "")
            delete next[String(identity)]
        else
            next[String(identity)] = message
        launchErrors = next
    }

    function launchAt(index: int) {
        const exec = browserRegistry.execAt(index)
        if (exec === "") return
        setLaunchError(targetIdentity, "")
        launcher.setPresentedUrl(presentedUrl)
        launcher.launch(exec, browserRegistry.idAt(index),
                        browserRegistry.dbusActivatableAt(index))
    }

    Component.onCompleted: {
        refreshFromPayload()
        backgroundEffect.setBlurRects(glass.blurRects)
    }

    Connections {
        target: queue
        function onCurrentChanged() {
            root.selectedIndex = 0
            root.redDissectionDismissed = false
        }
        function onPayloadChanged() { root.refreshFromPayload() }
        function onTargetRemoved(identity) {
            delete root.historyByTarget[String(identity)]
            root.setLaunchError(identity, "")
        }
    }

    Connections {
        target: launcher
        function onLaunchFailed(identity, message) { root.setLaunchError(identity, message) }
    }

    PickerSurface {
        id: glass
        objectName: "picker-glass"
        metrics: pickerMetrics
        anchors.fill: parent
        face: Qt.rect(mainFace.x, mainFace.y, mainFace.width, mainFace.height)
        topDrawer: Qt.rect(lightsDrawer.x, lightsDrawer.y, lightsDrawer.width, lightsDrawer.height)
        bottomDrawer: Qt.rect(anatomyDrawer.x, anatomyDrawer.y, anatomyDrawer.width, anatomyDrawer.height)
        rail: Qt.rect(history.x, history.y, history.width, history.height)
        readonly property var blurBackend: backgroundEffect
        blurAvailable: glass.blurBackend.blurAvailable
        onBlurRectsChanged: glass.blurBackend.setBlurRects(blurRects)
        onSilhouetteChanged: glass.blurBackend.setSilhouette(silhouette)
        Component.onCompleted: glass.blurBackend.setSilhouette(silhouette)
    }

    Item {
        id: lightsDrawer
        visible: root.lightsShown
        anchors.horizontalCenter: mainFace.horizontalCenter
        anchors.bottom: mainFace.top
        readonly property real maximumWidth: mainFace.width - 2 * root.drawerInset
        width: lightsDrawer.maximumWidth
        height: visible ? lights.implicitHeight + 2 * root.crownPadV + pickerMetrics.drawerContactAllowance : 0

        LightsStrip {
            id: lights
            metrics: pickerMetrics
            anchors.fill: parent
            anchors.leftMargin: root.crownPadH
            anchors.rightMargin: root.crownPadH
            anchors.topMargin: root.crownPadV
            anchors.bottomMargin: root.crownPadV + pickerMetrics.drawerContactAllowance
            maximumWidth: lightsDrawer.maximumWidth - 2 * root.crownPadH
            roster: pluginRoster
            trace: root.payloadTrace
            processing: queue.currentProcessing
        }
    }

    Item {
        id: anatomyDrawer
        visible: true
        anchors.horizontalCenter: mainFace.horizontalCenter
        anchors.top: mainFace.bottom
        readonly property int openPadTop: root.drawerPad
        readonly property int openPadBottom: pickerMetrics.px(6)
        readonly property int padTop: root.anatomyExpanded ? openPadTop : 0
        readonly property int padBottom: root.anatomyExpanded ? openPadBottom : 0
        readonly property real openHeight: anatomy.openHeight + openPadTop + openPadBottom
                                           + pickerMetrics.drawerContactAllowance
        readonly property int padH: root.anatomyExpanded ? root.drawerPad : 0
        width: mainFace.width - 2 * root.drawerInset
        height: anatomy.implicitHeight + padTop + padBottom + pickerMetrics.drawerContactAllowance

        DissectionPanel {
            id: anatomy
            metrics: pickerMetrics
            anchors.fill: parent
            anchors.leftMargin: anatomyDrawer.padH
            anchors.rightMargin: anatomyDrawer.padH
            anchors.topMargin: anatomyDrawer.padTop + pickerMetrics.drawerContactAllowance
            anchors.bottomMargin: anatomyDrawer.padBottom
            expanded: root.anatomyExpanded
            presentedUrl: root.presentedUrl
            domainParser: urlTools
            onToggleRequested: root.toggleAnatomy()
        }
    }

    Item {
        id: mainFace
        objectName: "picker-face"
        anchors.centerIn: parent
        width: root.faceWidth
        height: contents.implicitHeight + 2 * root.contentPad

        Column {
            id: contents
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: root.contentPad

            Item {
                width: parent.width
                height: browserView.count > 0 ? pickerMetrics.browserCellHeight : emptyLabel.implicitHeight

                ListView {
                    id: browserView
                    objectName: "picker-browsers"
                    anchors.centerIn: parent
                    width: Math.min(root.rowWidth, Math.max(0, parent.width - pickerMetrics.browserRowClearance))
                    height: parent.height
                    orientation: ListView.Horizontal
                    interactive: contentWidth > width
                    clip: true
                    model: browserRegistry
                    currentIndex: root.selectedIndex
                    spacing: root.rowSpacing
                    Accessible.role: Accessible.List
                    Accessible.name: qsTr("Browsers")
                    onCountChanged: root.selectedIndex = Math.min(root.selectedIndex, Math.max(0, count - 1))
                    delegate: BrowserDelegate {
                        required property int index
                        metrics: pickerMetrics
                        width: pickerMetrics.browserCellWidth
                        height: pickerMetrics.browserCellHeight
                        selected: index === root.selectedIndex
                        accent: root.accent
                        textStrong: root.textStrong
                        textFaint: root.textFaint
                        onHovered: root.selectedIndex = index
                        onLaunchRequested: root.launchAt(index)
                    }
                }

                Text {
                    id: emptyLabel
                    anchors.centerIn: parent
                    visible: browserView.count === 0
                    text: qsTr("No browsers found")
                    color: root.textFaint
                    font.family: "Inter"
                    font.pixelSize: pickerMetrics.px(13)
                }

                QueueChrome {
                    metrics: pickerMetrics
                    anchors.fill: parent
                    visible: root.queued
                    cursor: queue.cursor
                    count: queue.count
                    ink: root.textStrong
                    onMoveRequested: delta => queue.moveCursor(delta)
                }
            }

            // Reserve the queue status lane even for a single target. The
            // queue changes the chrome, not the face or browser row geometry.
            Item {
                width: parent.width
                height: queueStatus.implicitHeight + pickerMetrics.px(4)

                Text {
                    id: queueStatus
                    anchors.centerIn: parent
                    visible: root.queued
                    text: qsTr("%1 / %2").arg(queue.cursor + 1).arg(queue.count)
                    color: root.textSoft
                    font.family: "Inter"
                    font.pixelSize: pickerMetrics.px(10)
                }
            }

            TargetFooter {
                id: footer
                metrics: pickerMetrics
                objectName: "picker-footer"
                width: parent.width
                accent: root.accent
                textStrong: root.textStrong
                textFaint: root.textFaint
                presentedUrl: root.presentedUrl
                verdict: root.worstVerdict
                widthCapped: mainFace.width >= root.widthCap
                onCopyRequested: launcher.copyToClipboard(root.presentedUrl)
            }

            Text {
                objectName: "picker-alert"
                visible: text !== ""
                width: parent.width
                topPadding: pickerMetrics.px(8)
                text: root.launchError || (root.redVerdict ? qsTr("Flagged by %1").arg(root.verdictSource)
                                                               : root.drawerSettings.errorString)
                color: "#ff9292"
                font.family: "Inter"
                font.pixelSize: pickerMetrics.px(12)
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                Accessible.role: Accessible.Alert
            }
        }
    }

    VariantPills {
        id: history
        metrics: pickerMetrics
        objectName: "picker-history"
        anchors.right: mainFace.left
        anchors.verticalCenter: mainFace.verticalCenter
        spineHeight: Math.max(0, mainFace.height - 2 * root.spineInset)
        variants: root.variants
        selection: root.selectedVariant
        onSelectRequested: index => root.selectVariant(index)
    }

    Item {
        focus: true
        Keys.onPressed: event => {
            const modifiers = event.modifiers & ~Qt.KeypadModifier
            if (modifiers === Qt.ControlModifier && event.key === Qt.Key_C) {
                launcher.copyToClipboard(root.presentedUrl)
            } else if (event.key === Qt.Key_Escape && modifiers === Qt.ShiftModifier) {
                queue.clear()
            } else if (event.key === Qt.Key_Escape && modifiers === Qt.NoModifier) {
                queue.removeCurrent()
            } else if (modifiers === Qt.ShiftModifier && (event.key === Qt.Key_Left || event.key === Qt.Key_Right)) {
                queue.moveCursor(event.key === Qt.Key_Right ? 1 : -1)
            } else if (modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) {
                return
            } else if (event.key >= Qt.Key_0 && event.key <= Qt.Key_9) {
                root.selectVariant(event.key - Qt.Key_0)
            } else if (event.key >= Qt.Key_A && event.key <= Qt.Key_Z) {
                const index = browserRegistry.indexForShortcutHint(String.fromCharCode(event.key))
                if (index >= 0) root.launchAt(index)
            } else if (event.key === Qt.Key_Left || event.key === Qt.Key_Right) {
                if (browserView.count > 0) {
                    root.selectedIndex = Math.max(0, Math.min(root.selectedIndex
                        + (event.key === Qt.Key_Right ? 1 : -1), browserView.count - 1))
                    browserView.positionViewAtIndex(root.selectedIndex, ListView.Contain)
                }
            } else if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                root.selectVariant(Math.max(0, Math.min(root.selectedVariant
                    + (event.key === Qt.Key_Down ? 1 : -1), root.variants.length - 1)))
            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                root.launchAt(root.selectedIndex)
            } else {
                return
            }
            event.accepted = true
        }
    }
}
