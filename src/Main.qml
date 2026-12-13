import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import DipStick 1.0

ApplicationWindow {
    id: win
    width: 1120
    height: 740
    minimumWidth: 820
    minimumHeight: 540
    visible: true
    title: "DipStick"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    readonly property color surfaceColor: theme.colors.lighter_background || (theme.light ? "#F0F0F2" : "#1E222A")
    readonly property color borderColor: theme.colors.selection || (theme.light ? "#D0D4DC" : "#323846")
    readonly property color mutedColor: theme.colors.muted || theme.colors.dark_foreground || (theme.light ? "#5C6370" : "#9AA3B2")
    readonly property color goodColor: theme.colors.green || "#3FB950"
    readonly property color warnColor: theme.colors.yellow || "#D29922"
    readonly property color badColor: theme.colors.red || "#F85149"
    readonly property int cardRadius: Math.max(4, Math.min(12, theme.radius > 0 ? theme.radius : 8))

    property int selectedScanGroup: backend.multiBandGroup

    readonly property bool typing: freqDialog.opened || coaxLenDialog.opened || bandDialog.opened || help.opened

    function verdictColor(verdictStr) {
        if (verdictStr === "GOOD")
            return win.goodColor
        if (verdictStr === "OK")
            return win.warnColor
        if (verdictStr === "HIGH" || verdictStr === "OPEN")
            return win.badColor
        return win.mutedColor
    }

    function swrColor(swrVal) {
        if (swrVal <= 0.0)
            return win.mutedColor
        if (swrVal <= 1.5)
            return win.goodColor
        if (swrVal <= 2.0)
            return win.warnColor
        return win.badColor
    }

    function formatMHz(mhz) {
        if (mhz >= 1000.0)
            return mhz.toFixed(1)
        if (mhz >= 100.0)
            return mhz.toFixed(2)
        return mhz.toFixed(3)
    }

    function openFreqDialog(forTuneMode) {
        freqDialog.forTune = forTuneMode
        freqDialog.open()
    }

    function triggerPrimaryAction() {
        if (backend.mode === 0 || backend.mode === 2) {
            backend.triggerSweep()
        } else if (backend.mode === 1) {
            if (backend.tuneRunning)
                backend.stopTune()
            else
                backend.startTune()
        } else if (backend.mode === 3) {
            backend.runMultiBandScan(win.selectedScanGroup)
        } else if (backend.mode === 4) {
            backend.runCableCheck()
        } else if (backend.mode === 5) {
            if (backend.calStep >= 1 && backend.calStep <= 3)
                backend.captureCalStep()
            else
                backend.startCalibration(backend.calRangeIndex)
        }
    }

    component AccentButton: Button {
        id: abtn
        highlighted: true
        Material.roundedScale: theme.radius
        focusPolicy: Qt.NoFocus
        contentItem: Label {
            text: abtn.text
            font: abtn.font
            color: abtn.enabled ? theme.accentForeground : win.mutedColor
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
    }

    component SubtleButton: Button {
        id: sbtn
        Material.roundedScale: theme.radius
        focusPolicy: Qt.NoFocus
        flat: false
        leftPadding: 10
        rightPadding: 10
        contentItem: Label {
            text: sbtn.text
            font: sbtn.font
            color: sbtn.enabled ? theme.foreground : win.mutedColor
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    component CalStandardCard: Rectangle {
        id: csc
        property int kind: 0 // 0=OPEN, 1=SHORT, 2=LOAD
        property bool active: false

        color: active ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.10) : theme.background
        border.color: active ? theme.accent : win.borderColor
        border.width: active ? 2 : 1
        radius: Math.max(4, win.cardRadius - 2)
        implicitHeight: 112

        RowLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 12

            Canvas {
                id: partCanvas
                Layout.preferredWidth: 168
                Layout.fillHeight: true
                property int partKind: csc.kind
                onPartKindChanged: requestPaint()
                Component.onCompleted: requestPaint()

                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    var cy = height / 2

                    var goldHi = "#F8DA6C", gold = "#E0AE2A", goldDk = "#986E12"
                    var silHi  = "#E8EEF4", sil  = "#B2BCC6", silDk  = "#6C7682"
                    var cavity = "#10141C", ptfe = "#EBEBF0", pinCol = "#FFE878"

                    function drawOct(cx, cy2, r, fill) {
                        var d = r * 0.707
                        ctx.beginPath()
                        ctx.moveTo(cx - d, cy2 - r); ctx.lineTo(cx + d, cy2 - r)
                        ctx.lineTo(cx + r, cy2 - d); ctx.lineTo(cx + r, cy2 + d)
                        ctx.lineTo(cx + d, cy2 + r); ctx.lineTo(cx - d, cy2 + r)
                        ctx.lineTo(cx - r, cy2 + d); ctx.lineTo(cx - r, cy2 - d)
                        ctx.closePath()
                        ctx.fillStyle = fill
                        ctx.fill()
                    }

                    // Side view (left half)
                    if (partKind === 0) {
                        // OPEN: short hollow gold cap, no pin
                        ctx.fillStyle = gold;   ctx.fillRect(14, cy - 13, 24, 26)
                        ctx.fillStyle = goldHi; ctx.fillRect(14, cy - 13, 24, 5)
                        ctx.fillStyle = goldDk; ctx.fillRect(14, cy + 8, 24, 5)
                        ctx.fillStyle = cavity; ctx.fillRect(14, cy - 8, 16, 16)
                        ctx.fillStyle = "#6C7682"; ctx.fillRect(17, cy - 0.5, 10, 1)
                        ctx.fillStyle = gold;   ctx.fillRect(38, cy - 18, 20, 36)
                        ctx.fillStyle = goldHi; ctx.fillRect(38, cy - 18, 20, 7)
                        ctx.fillStyle = goldDk; ctx.fillRect(38, cy + 11, 20, 7)
                        ctx.fillStyle = gold;   ctx.fillRect(58, cy - 12, 18, 24)
                        ctx.fillStyle = goldHi; ctx.fillRect(58, cy - 12, 18, 5)
                        ctx.fillStyle = goldDk; ctx.fillRect(58, cy + 7, 18, 5)
                        ctx.fillStyle = cavity; ctx.fillRect(68, cy - 7, 8, 14)
                        ctx.fillStyle = cavity; ctx.font = "bold 11px sans-serif"; ctx.textAlign = "center"; ctx.textBaseline = "middle"
                        ctx.fillText("O", 48, cy)
                    } else if (partKind === 1) {
                        // SHORT: gold cap with solid center pin
                        ctx.fillStyle = gold;   ctx.fillRect(14, cy - 13, 24, 26)
                        ctx.fillStyle = goldHi; ctx.fillRect(14, cy - 13, 24, 5)
                        ctx.fillStyle = goldDk; ctx.fillRect(14, cy + 8, 24, 5)
                        ctx.fillStyle = cavity; ctx.fillRect(14, cy - 8, 15, 16)
                        ctx.fillStyle = pinCol; ctx.fillRect(8, cy - 2, 22, 4)
                        ctx.fillStyle = goldDk; ctx.fillRect(8, cy + 2, 22, 1)
                        ctx.fillStyle = gold;   ctx.fillRect(38, cy - 18, 20, 36)
                        ctx.fillStyle = goldHi; ctx.fillRect(38, cy - 18, 20, 7)
                        ctx.fillStyle = goldDk; ctx.fillRect(38, cy + 11, 20, 7)
                        ctx.fillStyle = gold;   ctx.fillRect(58, cy - 13, 20, 26)
                        ctx.fillStyle = goldHi; ctx.fillRect(58, cy - 13, 20, 5)
                        ctx.fillStyle = goldDk; ctx.fillRect(58, cy + 8, 20, 5)
                        ctx.fillStyle = cavity; ctx.font = "bold 11px sans-serif"; ctx.textAlign = "center"; ctx.textBaseline = "middle"
                        ctx.fillText("S", 48, cy)
                    } else {
                        // LOAD: longer silver 50 Ohm terminator with gold pin
                        ctx.fillStyle = sil;    ctx.fillRect(10, cy - 12, 18, 24)
                        ctx.fillStyle = silHi;  ctx.fillRect(10, cy - 12, 18, 4)
                        ctx.fillStyle = silDk;  ctx.fillRect(10, cy + 8, 18, 4)
                        ctx.fillStyle = cavity; ctx.fillRect(10, cy - 7, 12, 14)
                        ctx.fillStyle = pinCol; ctx.fillRect(4, cy - 2, 18, 4)
                        ctx.fillStyle = sil;    ctx.fillRect(28, cy - 17, 16, 34)
                        ctx.fillStyle = silHi;  ctx.fillRect(28, cy - 17, 16, 6)
                        ctx.fillStyle = silDk;  ctx.fillRect(28, cy + 11, 16, 6)
                        ctx.fillStyle = sil;    ctx.fillRect(44, cy - 13, 44, 26)
                        ctx.fillStyle = silHi;  ctx.fillRect(44, cy - 13, 44, 5)
                        ctx.fillStyle = silDk;  ctx.fillRect(44, cy + 8, 44, 5)
                        ctx.fillStyle = cavity; ctx.fillRect(50, cy - 8, 32, 16)
                        ctx.fillStyle = silHi;  ctx.font = "bold 10px sans-serif"; ctx.textAlign = "center"; ctx.textBaseline = "middle"
                        ctx.fillText("50\u03A9", 66, cy)
                    }

                    // End-on "look inside" view (right half)
                    var ex = 132
                    if (partKind === 0) {
                        drawOct(ex, cy, 24, goldDk)
                        drawOct(ex, cy, 22, gold)
                        drawOct(ex, cy, 15, goldHi)
                        drawOct(ex, cy, 13, cavity)
                    } else if (partKind === 1) {
                        drawOct(ex, cy, 24, goldDk)
                        drawOct(ex, cy, 22, gold)
                        drawOct(ex, cy, 15, goldHi)
                        drawOct(ex, cy, 13, cavity)
                        drawOct(ex, cy, 6, goldDk)
                        drawOct(ex, cy, 4.5, pinCol)
                    } else {
                        drawOct(ex, cy, 24, silDk)
                        drawOct(ex, cy, 22, sil)
                        drawOct(ex, cy, 15, ptfe)
                        drawOct(ex, cy, 6, goldDk)
                        drawOct(ex, cy, 4.5, pinCol)
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                Label {
                    Layout.fillWidth: true
                    text: csc.kind === 0 ? qsTr("OPEN — Gold Cap (No Pin)")
                        : csc.kind === 1 ? qsTr("SHORT — Gold Cap (Has Pin)")
                        : qsTr("LOAD — Silver 50 \u03A9 (Has Pin)")
                    font.pixelSize: 13
                    font.bold: true
                    color: csc.active ? theme.accent : theme.foreground
                    elide: Text.ElideRight
                }

                Label {
                    Layout.fillWidth: true
                    text: csc.kind === 0 ? qsTr("Hollow brass shell with NO center pin inside (or leave PORT 1 bare).")
                        : csc.kind === 1 ? qsTr("Short solid-backed brass cap with a bright gold center pin inside.")
                        : qsTr("Longer silver/steel terminator with a white insulator ring and gold pin.")
                    font.pixelSize: 11
                    color: win.mutedColor
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    component MetricCard: Rectangle {
        id: mcard
        property string label: ""
        property string value: "--"
        property string subtitle: ""
        property color valueColor: theme.foreground

        color: win.surfaceColor
        border.color: win.borderColor
        border.width: 1
        radius: win.cardRadius
        implicitHeight: subtitle !== "" ? 80 : 68

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 2

            Label {
                Layout.fillWidth: true
                text: mcard.label
                color: win.mutedColor
                font.pixelSize: 11
                font.bold: true
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                text: mcard.value
                color: mcard.valueColor
                font.pixelSize: 20
                font.bold: true
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                visible: mcard.subtitle !== ""
                text: mcard.subtitle
                color: win.mutedColor
                font.pixelSize: 11
                elide: Text.ElideRight
            }
        }
    }

    // Keyboard shortcuts
    Shortcut { sequence: "Space"; enabled: !win.typing; onActivated: win.triggerPrimaryAction() }
    Shortcut { sequence: "1"; enabled: !win.typing; onActivated: backend.setMode(0) }
    Shortcut { sequence: "2"; enabled: !win.typing; onActivated: backend.setMode(1) }
    Shortcut { sequence: "3"; enabled: !win.typing; onActivated: backend.setMode(2) }
    Shortcut { sequence: "4"; enabled: !win.typing; onActivated: backend.setMode(3) }
    Shortcut { sequence: "5"; enabled: !win.typing; onActivated: backend.setMode(4) }
    Shortcut { sequence: "6"; enabled: !win.typing; onActivated: backend.setMode(5) }
    Shortcut { sequence: "["; enabled: !win.typing; onActivated: backend.prevBand() }
    Shortcut { sequence: "]"; enabled: !win.typing; onActivated: backend.nextBand() }
    Shortcut { sequence: "B"; enabled: !win.typing; onActivated: bandDialog.open() }
    Shortcut { sequence: "M"; enabled: !win.typing; onActivated: backend.cycleSubMode() }
    Shortcut { sequence: "F"; enabled: !win.typing; onActivated: win.openFreqDialog(backend.mode === 1) }
    Shortcut { sequence: "S"; enabled: !win.typing && backend.mode === 1; onActivated: backend.cycleTuneStep() }
    Shortcut {
        sequence: "Left"
        enabled: !win.typing && (backend.mode === 0 || backend.mode === 1)
        onActivated: backend.mode === 1 ? backend.stepTuneFreq(-1) : backend.nudgeTarget(-1)
    }
    Shortcut {
        sequence: "Right"
        enabled: !win.typing && (backend.mode === 0 || backend.mode === 1)
        onActivated: backend.mode === 1 ? backend.stepTuneFreq(1) : backend.nudgeTarget(1)
    }
    Shortcut { sequence: "T"; enabled: !win.typing; onActivated: backend.toggleSimulator() }
    Shortcut { sequence: "C"; enabled: !win.typing; onActivated: backend.connectHardware() }
    Shortcut {
        sequence: "Escape"
        enabled: !win.typing
        onActivated: {
            if (backend.mode === 5 && backend.calStep >= 1 && backend.calStep <= 3)
                backend.cancelCalibration()
            else if (backend.mode === 1 && backend.tuneRunning)
                backend.stopTune()
        }
    }
    Shortcut {
        sequence: "?"
        enabled: !freqDialog.opened && !coaxLenDialog.opened && !bandDialog.opened
        onActivated: help.opened ? help.close() : help.open()
    }
    Shortcut { sequence: "Q"; enabled: !win.typing; onActivated: Qt.quit() }

    // Root container with RTL mirroring
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // =================================================================
            // Left Navigation Sidebar
            // =================================================================
            Rectangle {
                Layout.preferredWidth: 224
                Layout.fillHeight: true
                color: win.surfaceColor

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 12

                    // Branding Header
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            Layout.fillWidth: true
                            text: "DipStick"
                            font.pixelSize: 22
                            font.bold: true
                            color: theme.foreground
                        }
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("LiteVNA 64")
                            font.pixelSize: 12
                            color: win.mutedColor
                        }
                    }

                    // Connection Status Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: connCol.implicitHeight + 20
                        color: theme.background
                        border.color: win.borderColor
                        border.width: 1
                        radius: win.cardRadius

                        ColumnLayout {
                            id: connCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Rectangle {
                                    Layout.preferredWidth: 9
                                    Layout.preferredHeight: 9
                                    radius: 5
                                    color: backend.simulating ? theme.accent
                                                              : (backend.connected ? win.goodColor : win.badColor)
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: backend.deviceLabel
                                    font.pixelSize: 12
                                    font.bold: true
                                    elide: Text.ElideRight
                                }

                                Rectangle {
                                    visible: backend.connected && backend.batteryPct > 0
                                    Layout.preferredHeight: 18
                                    implicitWidth: batLbl.implicitWidth + 10
                                    radius: 4
                                    color: win.surfaceColor
                                    border.color: win.borderColor
                                    border.width: 1

                                    Label {
                                        id: batLbl
                                        anchors.centerIn: parent
                                        text: backend.batteryPct + "%"
                                        font.pixelSize: 10
                                        font.bold: true
                                        color: backend.batteryPct < 20 ? win.badColor : win.goodColor
                                    }
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: backend.statusError !== ""
                                text: backend.statusError
                                color: win.badColor
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                SubtleButton {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 30
                                    text: qsTr("Connect")
                                    font.pixelSize: 11
                                    topPadding: 2
                                    bottomPadding: 2
                                    leftPadding: 6
                                    rightPadding: 6
                                    onClicked: backend.connectHardware()
                                }

                                Button {
                                    id: demoBtn
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 30
                                    text: backend.simulating ? qsTr("Exit Demo") : qsTr("Demo")
                                    font.pixelSize: 11
                                    highlighted: backend.simulating
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    topPadding: 2
                                    bottomPadding: 2
                                    leftPadding: 6
                                    rightPadding: 6
                                    onClicked: backend.toggleSimulator()
                                    contentItem: Label {
                                        text: demoBtn.text
                                        font: demoBtn.font
                                        color: demoBtn.highlighted ? theme.accentForeground : theme.foreground
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }

                    // Mode Navigation List
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Repeater {
                            model: [
                                { mode: 0, key: "1", label: qsTr("Antenna Check") },
                                { mode: 1, key: "2", label: qsTr("Tune Mode") },
                                { mode: 2, key: "3", label: qsTr("SWR & Smith") },
                                { mode: 3, key: "4", label: qsTr("Multi-Band Scan") },
                                { mode: 4, key: "5", label: qsTr("Cable & Coax") },
                                { mode: 5, key: "6", label: qsTr("Calibrate (SOL)") }
                            ]

                            delegate: Rectangle {
                                id: navRow
                                required property var modelData
                                readonly property bool active: backend.mode === modelData.mode
                                objectName: "navMode" + modelData.mode

                                Layout.fillWidth: true
                                Layout.preferredHeight: 38
                                radius: Math.min(6, win.cardRadius)
                                color: active ? win.borderColor : (navHover.containsMouse ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.06) : "transparent")

                                Rectangle {
                                    visible: navRow.active
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    anchors.margins: 6
                                    width: 3
                                    radius: 2
                                    color: theme.accent
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 14
                                    anchors.rightMargin: 10
                                    spacing: 8

                                    Label {
                                        Layout.fillWidth: true
                                        text: navRow.modelData.label
                                        font.pixelSize: 13
                                        font.bold: navRow.active
                                        color: navRow.active ? theme.foreground : win.mutedColor
                                        elide: Text.ElideRight
                                    }

                                    Rectangle {
                                        Layout.preferredWidth: 20
                                        Layout.preferredHeight: 20
                                        radius: 4
                                        color: navRow.active ? theme.accent : theme.background
                                        border.color: navRow.active ? theme.accent : win.borderColor
                                        border.width: 1

                                        Label {
                                            anchors.centerIn: parent
                                            text: navRow.modelData.key
                                            font.pixelSize: 11
                                            font.bold: true
                                            color: navRow.active ? theme.accentForeground : win.mutedColor
                                        }
                                    }
                                }

                                MouseArea {
                                    id: navHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.setMode(navRow.modelData.mode)
                                }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    // Bottom Quick Settings: ITU Region & Z0
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: win.borderColor
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        // ITU Region Selector
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Label {
                                Layout.preferredWidth: 34
                                text: qsTr("ITU")
                                font.pixelSize: 11
                                font.bold: true
                                color: win.mutedColor
                            }

                            Repeater {
                                model: [
                                    { region: 1, label: "R1" },
                                    { region: 2, label: "R2" },
                                    { region: 3, label: "R3" }
                                ]
                                delegate: Button {
                                    id: ituBtn
                                    required property var modelData
                                    readonly property bool active: backend.ituRegion === modelData.region
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 28
                                    text: modelData.label
                                    font.pixelSize: 11
                                    font.bold: active
                                    highlighted: active
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    topPadding: 2
                                    bottomPadding: 2
                                    leftPadding: 4
                                    rightPadding: 4
                                    onClicked: backend.setItuRegion(modelData.region)
                                    contentItem: Label {
                                        text: ituBtn.text
                                        font: ituBtn.font
                                        color: ituBtn.active ? theme.accentForeground : theme.foreground
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }
                        }

                        // Reference Impedance Selector
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Label {
                                Layout.preferredWidth: 34
                                text: qsTr("Z0")
                                font.pixelSize: 11
                                font.bold: true
                                color: win.mutedColor
                            }

                            Repeater {
                                model: [
                                    { ohms: 50, label: "50 \u03A9" },
                                    { ohms: 75, label: "75 \u03A9" }
                                ]
                                delegate: Button {
                                    id: z0Btn
                                    required property var modelData
                                    readonly property bool active: backend.refImpedance === modelData.ohms
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 28
                                    text: modelData.label
                                    font.pixelSize: 11
                                    font.bold: active
                                    highlighted: active
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    topPadding: 2
                                    bottomPadding: 2
                                    leftPadding: 4
                                    rightPadding: 4
                                    onClicked: backend.setRefImpedance(modelData.ohms)
                                    contentItem: Label {
                                        text: z0Btn.text
                                        font: z0Btn.font
                                        color: z0Btn.active ? theme.accentForeground : theme.foreground
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }
                        }

                        // Shortcuts Footer Hint
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 30
                            radius: Math.min(6, win.cardRadius)
                            color: helpHintHover.containsMouse ? win.borderColor : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 6
                                anchors.rightMargin: 6
                                spacing: 8

                                Rectangle {
                                    Layout.preferredWidth: 20
                                    Layout.preferredHeight: 20
                                    radius: 4
                                    color: theme.background
                                    border.color: win.borderColor
                                    border.width: 1

                                    Label {
                                        anchors.centerIn: parent
                                        text: "?"
                                        font.pixelSize: 11
                                        font.bold: true
                                        color: theme.accent
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Shortcuts")
                                    font.pixelSize: 12
                                    color: win.mutedColor
                                }
                            }

                            MouseArea {
                                id: helpHintHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: help.open()
                            }
                        }
                    }
                }
            }

            // Vertical divider
            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: win.borderColor
            }

            // =================================================================
            // Right Main Content Stack
            // =================================================================
            StackLayout {
                id: pages
                objectName: "pages"
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: backend.mode

                // -------------------------------------------------------------
                // Page 0: Antenna Check
                // -------------------------------------------------------------
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 14

                        // Top Toolbar
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            SubtleButton {
                                Layout.preferredWidth: 38
                                Layout.preferredHeight: 38
                                leftPadding: 0
                                rightPadding: 0
                                text: "\u25C0"
                                onClicked: backend.prevBand()
                            }

                            SubtleButton {
                                id: bandPillBtn
                                Layout.preferredHeight: 38
                                text: backend.currentBandName + "  \u00B7  " + backend.currentBandRangeText
                                font.bold: true
                                onClicked: bandDialog.open()
                            }

                            SubtleButton {
                                Layout.preferredWidth: 38
                                Layout.preferredHeight: 38
                                leftPadding: 0
                                rightPadding: 0
                                text: "\u25B6"
                                onClicked: backend.nextBand()
                            }

                            SubtleButton {
                                Layout.preferredHeight: 38
                                text: backend.currentSubModeName
                                onClicked: backend.cycleSubMode()
                            }

                            Rectangle {
                                Layout.preferredHeight: 30
                                implicitWidth: calPillLbl.implicitWidth + 18
                                radius: 15
                                color: backend.hasCalForCurrentBand
                                           ? Qt.rgba(win.goodColor.r, win.goodColor.g, win.goodColor.b, 0.18)
                                           : win.surfaceColor
                                border.color: backend.hasCalForCurrentBand ? win.goodColor : win.borderColor
                                border.width: 1

                                Label {
                                    id: calPillLbl
                                    anchors.centerIn: parent
                                    text: backend.calStatusText
                                    font.pixelSize: 11
                                    font.bold: true
                                    color: backend.hasCalForCurrentBand ? win.goodColor : win.mutedColor
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.setMode(5)
                                }
                            }

                            Item { Layout.fillWidth: true }

                            BusyIndicator {
                                Layout.preferredWidth: 26
                                Layout.preferredHeight: 26
                                running: backend.sweeping && backend.mode === 0
                                visible: running
                            }

                            AccentButton {
                                id: sweepButton
                                objectName: "sweepButton"
                                Layout.preferredHeight: 38
                                Layout.minimumWidth: 108
                                text: backend.sweeping ? qsTr("Sweeping\u2026") : qsTr("Sweep")
                                enabled: backend.connected && !backend.sweeping
                                onClicked: backend.triggerSweep()
                            }
                        }

                        // Hero Readout Card
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: heroRow.implicitHeight + 28
                            color: win.surfaceColor
                            border.color: win.borderColor
                            border.width: 1
                            radius: win.cardRadius

                            RowLayout {
                                id: heroRow
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 20

                                // Giant SWR Readout
                                ColumnLayout {
                                    Layout.minimumWidth: 160
                                    spacing: 2

                                    Label {
                                        text: qsTr("TARGET SWR")
                                        font.pixelSize: 11
                                        font.bold: true
                                        color: win.mutedColor
                                    }

                                    Label {
                                        id: heroSwr
                                        objectName: "heroSwr"
                                        text: backend.targetSwrText
                                        font.pixelSize: 60
                                        font.bold: true
                                        color: win.verdictColor(backend.verdict)
                                    }
                                }

                                // Verdict, Rating Squares & Target Frequency
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    RowLayout {
                                        spacing: 12

                                        Rectangle {
                                            Layout.preferredHeight: 26
                                            implicitWidth: verdictBadgeLbl.implicitWidth + 20
                                            radius: 5
                                            color: Qt.rgba(win.verdictColor(backend.verdict).r,
                                                           win.verdictColor(backend.verdict).g,
                                                           win.verdictColor(backend.verdict).b,
                                                           0.20)
                                            border.color: win.verdictColor(backend.verdict)
                                            border.width: 1

                                            Label {
                                                id: verdictBadgeLbl
                                                anchors.centerIn: parent
                                                text: backend.verdict
                                                font.pixelSize: 12
                                                font.bold: true
                                                color: win.verdictColor(backend.verdict)
                                            }
                                        }

                                        RowLayout {
                                            spacing: 4
                                            Repeater {
                                                model: 5
                                                delegate: Rectangle {
                                                    required property int index
                                                    Layout.preferredWidth: 14
                                                    Layout.preferredHeight: 14
                                                    radius: 3
                                                    color: index < backend.stars
                                                               ? win.verdictColor(backend.verdict)
                                                               : win.borderColor
                                                }
                                            }
                                        }
                                    }

                                    RowLayout {
                                        spacing: 6

                                        Label {
                                            text: qsTr("Target:")
                                            font.pixelSize: 12
                                            color: win.mutedColor
                                        }

                                        SubtleButton {
                                            Layout.preferredHeight: 32
                                            text: win.formatMHz(backend.targetFreqMHz) + " MHz"
                                            font.bold: true
                                            font.pixelSize: 13
                                            topPadding: 2
                                            bottomPadding: 2
                                            onClicked: win.openFreqDialog(false)
                                        }

                                        SubtleButton {
                                            Layout.preferredWidth: 32
                                            Layout.preferredHeight: 32
                                            leftPadding: 0
                                            rightPadding: 0
                                            text: "\u2212"
                                            topPadding: 2
                                            bottomPadding: 2
                                            onClicked: backend.nudgeTarget(-1)
                                        }

                                        SubtleButton {
                                            Layout.preferredWidth: 32
                                            Layout.preferredHeight: 32
                                            leftPadding: 0
                                            rightPadding: 0
                                            text: "+"
                                            topPadding: 2
                                            bottomPadding: 2
                                            onClicked: backend.nudgeTarget(1)
                                        }

                                        SubtleButton {
                                            Layout.preferredHeight: 32
                                            text: qsTr("Reset")
                                            font.pixelSize: 12
                                            topPadding: 2
                                            bottomPadding: 2
                                            onClicked: backend.resetTargetToMode()
                                        }
                                    }
                                }

                                // Trim Hint Callout
                                Rectangle {
                                    Layout.preferredWidth: 250
                                    Layout.fillHeight: true
                                    color: theme.background
                                    border.color: backend.trimHint === "ON TARGET" ? win.goodColor : win.borderColor
                                    border.width: 1
                                    radius: Math.max(4, win.cardRadius - 2)

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 12
                                        spacing: 4

                                        Label {
                                            Layout.fillWidth: true
                                            text: qsTr("TRIM HINT")
                                            font.pixelSize: 10
                                            font.bold: true
                                            color: win.mutedColor
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            text: backend.trimHint
                                            font.pixelSize: 16
                                            font.bold: true
                                            color: backend.trimHint === "ON TARGET" ? win.goodColor : theme.accent
                                            elide: Text.ElideRight
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            text: backend.trimDetail
                                            font.pixelSize: 12
                                            color: win.mutedColor
                                            wrapMode: Text.Wrap
                                        }
                                    }
                                }
                            }
                        }

                        // 4-Card Metrics Strip
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            MetricCard {
                                Layout.fillWidth: true
                                label: qsTr("Best Dip")
                                value: backend.bestSwrText
                                subtitle: backend.bestFreqText
                                valueColor: win.swrColor(backend.bestSwr)
                            }

                            MetricCard {
                                Layout.fillWidth: true
                                label: qsTr("2:1 Bandwidth")
                                value: backend.bw2to1Text
                                subtitle: qsTr("SWR \u2264 2.0")
                            }

                            MetricCard {
                                Layout.fillWidth: true
                                label: qsTr("Impedance")
                                value: backend.impedanceText
                                subtitle: qsTr("Ref %1 \u03A9").arg(backend.refImpedance)
                            }

                            MetricCard {
                                Layout.fillWidth: true
                                label: qsTr("Return Loss")
                                value: backend.returnLossText
                                subtitle: qsTr("At target")
                            }
                        }

                        // Live Embedded SWR Chart
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumHeight: 190
                            color: win.surfaceColor
                            border.color: win.borderColor
                            border.width: 1
                            radius: win.cardRadius

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12

                                    Label {
                                        text: qsTr("SWR Sweep")
                                        font.pixelSize: 12
                                        font.bold: true
                                        color: win.mutedColor
                                    }

                                    Item { Layout.fillWidth: true }

                                    Label {
                                        text: qsTr("Marker: %1  \u00B7  SWR %2  \u00B7  %3  \u00B7  %4")
                                                  .arg(backend.markerFreqText)
                                                  .arg(backend.markerSwrText)
                                                  .arg(backend.markerImpedanceText)
                                                  .arg(backend.markerRlText)
                                        font.pixelSize: 12
                                        color: win.mutedColor
                                        elide: Text.ElideRight
                                    }
                                }

                                SwrChart {
                                    id: homeSwrChart
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    points: backend.sweepPoints
                                    bandLoMHz: backend.bandLoMHz
                                    bandHiMHz: backend.bandHiMHz
                                    targetFreqMHz: backend.targetFreqMHz
                                    bestFreqMHz: backend.bestFreqMHz
                                    bestSwr: backend.bestSwr
                                    markerIndex: backend.markerIndex
                                    backgroundColor: win.surfaceColor
                                    foregroundColor: theme.foreground
                                    accentColor: theme.accent
                                    mutedColor: win.mutedColor
                                    goodColor: win.goodColor
                                    warnColor: win.warnColor
                                    badColor: win.badColor
                                    selectionColor: theme.accent
                                    onMarkerIndexChanged: {
                                        if (markerIndex >= 0 && markerIndex !== backend.markerIndex)
                                            backend.setMarkerIndex(markerIndex)
                                    }
                                }
                            }
                        }
                    }
                }

                // -------------------------------------------------------------
                // Page 1: Tune Mode
                // -------------------------------------------------------------
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 16

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Label {
                                    text: qsTr("Live Tune Mode")
                                    font.pixelSize: 22
                                    font.bold: true
                                }
                                Label {
                                    text: qsTr("Continuous single-frequency SWR meter")
                                    font.pixelSize: 12
                                    color: win.mutedColor
                                }
                            }

                            AccentButton {
                                Layout.preferredHeight: 40
                                Layout.minimumWidth: 120
                                text: backend.tuneRunning ? qsTr("Stop") : qsTr("Start")
                                enabled: backend.connected
                                onClicked: backend.tuneRunning ? backend.stopTune() : backend.startTune()
                            }
                        }

                        // Frequency Control Card
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: tuneFreqRow.implicitHeight + 24
                            color: win.surfaceColor
                            border.color: win.borderColor
                            border.width: 1
                            radius: win.cardRadius

                            RowLayout {
                                id: tuneFreqRow
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 10

                                SubtleButton {
                                    Layout.preferredWidth: 44
                                    Layout.preferredHeight: 44
                                    leftPadding: 0
                                    rightPadding: 0
                                    text: "\u2212"
                                    font.pixelSize: 20
                                    onClicked: backend.stepTuneFreq(-1)
                                }

                                SubtleButton {
                                    Layout.preferredHeight: 44
                                    Layout.minimumWidth: 220
                                    text: win.formatMHz(backend.tuneFreqMHz) + " MHz"
                                    font.pixelSize: 24
                                    font.bold: true
                                    onClicked: win.openFreqDialog(true)
                                }

                                SubtleButton {
                                    Layout.preferredWidth: 44
                                    Layout.preferredHeight: 44
                                    leftPadding: 0
                                    rightPadding: 0
                                    text: "+"
                                    font.pixelSize: 20
                                    onClicked: backend.stepTuneFreq(1)
                                }

                                Item { Layout.fillWidth: true }

                                SubtleButton {
                                    Layout.preferredHeight: 40
                                    text: qsTr("Step: %1 kHz").arg(backend.tuneStepKHz)
                                    onClicked: backend.cycleTuneStep()
                                }
                            }
                        }

                        // Giant Live SWR Meter Card
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            color: win.surfaceColor
                            border.color: win.borderColor
                            border.width: 1
                            radius: win.cardRadius

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 24
                                spacing: 20

                                RowLayout {
                                    Layout.fillWidth: true
                                    Item { Layout.fillWidth: true }

                                    Rectangle {
                                        Layout.preferredHeight: 24
                                        implicitWidth: tuneStateLbl.implicitWidth + 18
                                        radius: 12
                                        color: backend.tuneRunning
                                                   ? Qt.rgba(win.goodColor.r, win.goodColor.g, win.goodColor.b, 0.2)
                                                   : theme.background
                                        border.color: backend.tuneRunning ? win.goodColor : win.borderColor
                                        border.width: 1

                                        Label {
                                            id: tuneStateLbl
                                            anchors.centerIn: parent
                                            text: backend.tuneRunning ? qsTr("LIVE") : qsTr("PAUSED")
                                            font.pixelSize: 11
                                            font.bold: true
                                            color: backend.tuneRunning ? win.goodColor : win.mutedColor
                                        }
                                    }
                                }

                                Item { Layout.fillHeight: true }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: backend.tuneSwrText
                                    font.pixelSize: 76
                                    font.bold: true
                                    color: win.swrColor(backend.tuneSwr)
                                }

                                // Horizontal Color-Graded SWR Bar Gauge (1.0 .. 5.0)
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.maximumWidth: 680
                                    Layout.alignment: Qt.AlignHCenter
                                    spacing: 6

                                    Rectangle {
                                        id: gaugeTrack
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 24
                                        radius: 12
                                        color: theme.background
                                        border.color: win.borderColor
                                        border.width: 1
                                        clip: true

                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            radius: 12
                                            width: backend.tuneSwr >= 1.0
                                                       ? Math.max(12, parent.width * Math.max(0.0, Math.min(1.0, (backend.tuneSwr - 1.0) / 4.0)))
                                                       : 0
                                            color: win.swrColor(backend.tuneSwr)

                                            Behavior on width {
                                                NumberAnimation { duration: 90 }
                                            }
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Label { text: "1.0"; font.pixelSize: 11; color: win.goodColor }
                                        Item { Layout.fillWidth: true }
                                        Label { text: "1.5"; font.pixelSize: 11; color: win.goodColor }
                                        Item { Layout.fillWidth: true }
                                        Label { text: "2.0"; font.pixelSize: 11; color: win.warnColor }
                                        Item { Layout.fillWidth: true }
                                        Label { text: "3.0"; font.pixelSize: 11; color: win.badColor }
                                        Item { Layout.fillWidth: true }
                                        Label { text: "5.0+"; font.pixelSize: 11; color: win.badColor }
                                    }
                                }

                                Item { Layout.fillHeight: true }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12

                                    MetricCard {
                                        Layout.fillWidth: true
                                        label: qsTr("Impedance")
                                        value: backend.tuneImpedanceText
                                        subtitle: qsTr("Ref %1 \u03A9").arg(backend.refImpedance)
                                    }

                                    MetricCard {
                                        Layout.fillWidth: true
                                        label: qsTr("Return Loss")
                                        value: backend.tuneRlText
                                        subtitle: qsTr("Live sample")
                                    }
                                }
                            }
                        }
                    }
                }

                // -------------------------------------------------------------
                // Page 2: SWR & Smith Charts
                // -------------------------------------------------------------
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            SubtleButton {
                                Layout.preferredWidth: 38
                                Layout.preferredHeight: 38
                                leftPadding: 0
                                rightPadding: 0
                                text: "\u25C0"
                                onClicked: backend.prevBand()
                            }

                            SubtleButton {
                                Layout.preferredHeight: 38
                                text: backend.currentBandName + "  \u00B7  " + backend.currentBandRangeText
                                font.bold: true
                                onClicked: bandDialog.open()
                            }

                            SubtleButton {
                                Layout.preferredWidth: 38
                                Layout.preferredHeight: 38
                                leftPadding: 0
                                rightPadding: 0
                                text: "\u25B6"
                                onClicked: backend.nextBand()
                            }

                            SubtleButton {
                                Layout.preferredHeight: 38
                                text: backend.currentSubModeName
                                onClicked: backend.cycleSubMode()
                            }

                            Item { Layout.fillWidth: true }

                            AccentButton {
                                Layout.preferredHeight: 38
                                Layout.minimumWidth: 108
                                text: backend.sweeping ? qsTr("Sweeping\u2026") : qsTr("Sweep")
                                enabled: backend.connected && !backend.sweeping
                                onClicked: backend.triggerSweep()
                            }
                        }

                        // Marker Readout Bar
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: markerBarRow.implicitHeight + 16
                            color: win.surfaceColor
                            border.color: win.borderColor
                            border.width: 1
                            radius: win.cardRadius

                            RowLayout {
                                id: markerBarRow
                                anchors.fill: parent
                                anchors.margins: 8
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                spacing: 20

                                Label {
                                    text: qsTr("Marker: %1").arg(backend.markerFreqText)
                                    font.bold: true
                                    font.pixelSize: 13
                                    color: theme.accent
                                }

                                Label {
                                    text: qsTr("SWR: %1").arg(backend.markerSwrText)
                                    font.bold: true
                                    font.pixelSize: 13
                                }

                                Label {
                                    text: qsTr("Z: %1").arg(backend.markerImpedanceText)
                                    font.pixelSize: 13
                                    color: win.mutedColor
                                }

                                Label {
                                    text: qsTr("RL: %1").arg(backend.markerRlText)
                                    font.pixelSize: 13
                                    color: win.mutedColor
                                }

                                Item { Layout.fillWidth: true }

                                Label {
                                    text: qsTr("Click or drag either chart to move marker")
                                    font.pixelSize: 11
                                    color: win.mutedColor
                                }
                            }
                        }

                        // Split SWR + Smith Charts
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 12

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 55
                                Layout.fillHeight: true
                                color: win.surfaceColor
                                border.color: win.borderColor
                                border.width: 1
                                radius: win.cardRadius

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 6

                                    Label {
                                        text: qsTr("SWR Sweep")
                                        font.pixelSize: 12
                                        font.bold: true
                                        color: win.mutedColor
                                    }

                                    SwrChart {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        points: backend.sweepPoints
                                        bandLoMHz: backend.bandLoMHz
                                        bandHiMHz: backend.bandHiMHz
                                        targetFreqMHz: backend.targetFreqMHz
                                        bestFreqMHz: backend.bestFreqMHz
                                        bestSwr: backend.bestSwr
                                        markerIndex: backend.markerIndex
                                        backgroundColor: win.surfaceColor
                                        foregroundColor: theme.foreground
                                        accentColor: theme.accent
                                        mutedColor: win.mutedColor
                                        goodColor: win.goodColor
                                        warnColor: win.warnColor
                                        badColor: win.badColor
                                        selectionColor: theme.accent
                                        onMarkerIndexChanged: {
                                            if (markerIndex >= 0 && markerIndex !== backend.markerIndex)
                                                backend.setMarkerIndex(markerIndex)
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 45
                                Layout.fillHeight: true
                                color: win.surfaceColor
                                border.color: win.borderColor
                                border.width: 1
                                radius: win.cardRadius

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 6

                                    Label {
                                        text: qsTr("Smith Chart")
                                        font.pixelSize: 12
                                        font.bold: true
                                        color: win.mutedColor
                                    }

                                    SmithChart {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        points: backend.sweepPoints
                                        markerIndex: backend.markerIndex
                                        targetFreqMHz: backend.targetFreqMHz
                                        backgroundColor: win.surfaceColor
                                        foregroundColor: theme.foreground
                                        accentColor: theme.accent
                                        mutedColor: win.mutedColor
                                        goodColor: win.goodColor
                                        warnColor: win.warnColor
                                        selectionColor: theme.accent
                                        onMarkerIndexChanged: {
                                            if (markerIndex >= 0 && markerIndex !== backend.markerIndex)
                                                backend.setMarkerIndex(markerIndex)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // -------------------------------------------------------------
                // Page 3: Multi-Band Scan
                // -------------------------------------------------------------
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 14

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Label {
                                text: qsTr("Multi-Band Scan")
                                font.pixelSize: 22
                                font.bold: true
                            }

                            Item { Layout.preferredWidth: 12 }

                            Repeater {
                                model: [
                                    { group: 0, label: qsTr("HF") },
                                    { group: 1, label: qsTr("VHF / UHF") },
                                    { group: 2, label: qsTr("All Bands") }
                                ]
                                delegate: Button {
                                    id: grpBtn
                                    required property var modelData
                                    readonly property bool active: win.selectedScanGroup === modelData.group
                                    Layout.preferredHeight: 36
                                    text: modelData.label
                                    highlighted: active
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    onClicked: win.selectedScanGroup = modelData.group
                                    contentItem: Label {
                                        text: grpBtn.text
                                        font: grpBtn.font
                                        color: grpBtn.active ? theme.accentForeground : theme.foreground
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }

                            Item { Layout.fillWidth: true }

                            AccentButton {
                                Layout.preferredHeight: 38
                                Layout.minimumWidth: 120
                                text: backend.sweeping && backend.mode === 3 ? qsTr("Scanning\u2026") : qsTr("Scan Bands")
                                enabled: backend.connected && !backend.sweeping
                                onClicked: backend.runMultiBandScan(win.selectedScanGroup)
                            }
                        }

                        ProgressBar {
                            Layout.fillWidth: true
                            visible: backend.sweeping && backend.mode === 3
                            from: 0.0
                            to: 1.0
                            value: backend.multiBandProgress
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            color: win.surfaceColor
                            border.color: win.borderColor
                            border.width: 1
                            radius: win.cardRadius

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 8

                                // Table Header
                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 10
                                    Layout.rightMargin: 10
                                    spacing: 12

                                    Label { Layout.preferredWidth: 140; text: qsTr("Band"); font.pixelSize: 11; font.bold: true; color: win.mutedColor }
                                    Label { Layout.preferredWidth: 100; text: qsTr("Best SWR"); font.pixelSize: 11; font.bold: true; color: win.mutedColor }
                                    Label { Layout.fillWidth: true; text: qsTr("Best Frequency"); font.pixelSize: 11; font.bold: true; color: win.mutedColor }
                                    Label { Layout.preferredWidth: 100; text: qsTr("Rating"); font.pixelSize: 11; font.bold: true; color: win.mutedColor }
                                    Label { Layout.preferredWidth: 84; text: qsTr("Verdict"); font.pixelSize: 11; font.bold: true; color: win.mutedColor }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: win.borderColor
                                }

                                Item {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true

                                    ListView {
                                        anchors.fill: parent
                                        clip: true
                                        spacing: 4
                                        model: backend.multiBandResults
                                        delegate: Rectangle {
                                            id: mbRow
                                            required property var modelData
                                            width: ListView.view.width
                                            height: 44
                                            radius: Math.min(6, win.cardRadius)
                                            color: mbHover.containsMouse ? win.borderColor : theme.background
                                            border.color: win.borderColor
                                            border.width: 1

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 10
                                                anchors.rightMargin: 10
                                                spacing: 12

                                                Label {
                                                    Layout.preferredWidth: 140
                                                    text: mbRow.modelData.name
                                                    font.bold: true
                                                    elide: Text.ElideRight
                                                }
                                                Label {
                                                    Layout.preferredWidth: 100
                                                    text: mbRow.modelData.bestSwrText
                                                    font.bold: true
                                                    color: win.verdictColor(mbRow.modelData.verdict)
                                                }
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: mbRow.modelData.bestFreqText
                                                    color: win.mutedColor
                                                    elide: Text.ElideRight
                                                }
                                                RowLayout {
                                                    Layout.preferredWidth: 100
                                                    spacing: 3
                                                    Repeater {
                                                        model: 5
                                                        delegate: Rectangle {
                                                            required property int index
                                                            Layout.preferredWidth: 12
                                                            Layout.preferredHeight: 12
                                                            radius: 2
                                                            color: index < mbRow.modelData.stars
                                                                       ? win.verdictColor(mbRow.modelData.verdict)
                                                                       : win.borderColor
                                                        }
                                                    }
                                                }
                                                Label {
                                                    Layout.preferredWidth: 84
                                                    text: mbRow.modelData.verdict
                                                    font.bold: true
                                                    font.pixelSize: 12
                                                    color: win.verdictColor(mbRow.modelData.verdict)
                                                }
                                            }

                                            MouseArea {
                                                id: mbHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    backend.selectBand(mbRow.modelData.bandIndex)
                                                    backend.setMode(0)
                                                }
                                            }
                                        }
                                    }

                                    Label {
                                        anchors.centerIn: parent
                                        visible: backend.multiBandResults.length === 0
                                        text: qsTr("Press Space or click Scan Bands to sweep across bands")
                                        color: win.mutedColor
                                    }
                                }
                            }
                        }
                    }
                }

                // -------------------------------------------------------------
                // Page 4: Cable Check & Coax Test
                // -------------------------------------------------------------
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 14

                        Label {
                            text: qsTr("Cable Check & Coax Test")
                            font.pixelSize: 22
                            font.bold: true
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 16

                            // Left Card: Cable Check
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 55
                                Layout.fillHeight: true
                                color: win.surfaceColor
                                border.color: win.borderColor
                                border.width: 1
                                radius: win.cardRadius

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 16
                                    spacing: 12

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Label { text: qsTr("Cable Check"); font.pixelSize: 16; font.bold: true }
                                        Label {
                                            Layout.fillWidth: true
                                            text: qsTr("Measure coax length, far-end state, and attenuation")
                                            font.pixelSize: 12
                                            color: win.mutedColor
                                            wrapMode: Text.Wrap
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        ComboBox {
                                            id: coaxCombo
                                            Layout.fillWidth: true
                                            model: backend.coaxPresets
                                            textRole: "name"
                                            currentIndex: backend.coaxPresetIndex
                                            Material.roundedScale: theme.radius
                                            onActivated: function(idx) { backend.setCoaxPreset(idx) }
                                        }

                                        SpinBox {
                                            id: vfSpin
                                            Layout.preferredWidth: 118
                                            visible: backend.coaxPresetIndex >= 0
                                                     && backend.coaxPresetIndex < backend.coaxPresets.length
                                                     && backend.coaxPresets[backend.coaxPresetIndex].isCustom
                                            from: 10
                                            to: 100
                                            value: Math.round(backend.customVf * 100)
                                            textFromValue: function(v) { return (v / 100.0).toFixed(2) }
                                            valueFromText: function(t) { return Math.round(parseFloat(t) * 100) }
                                            onValueModified: backend.setCustomVf(value / 100.0)
                                        }

                                        AccentButton {
                                            Layout.preferredHeight: 40
                                            text: qsTr("Measure Cable")
                                            enabled: backend.connected && !backend.sweeping
                                            onClicked: backend.runCableCheck()
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        MetricCard {
                                            Layout.fillWidth: true
                                            label: qsTr("Length")
                                            value: backend.cableLengthText
                                        }

                                        MetricCard {
                                            Layout.fillWidth: true
                                            label: qsTr("Far End")
                                            value: backend.cableEndState
                                            valueColor: backend.cableEndState === "LOADED" ? win.warnColor : theme.accent
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: backend.cableWarning !== ""
                                        text: backend.cableWarning
                                        color: win.warnColor
                                        font.pixelSize: 12
                                        wrapMode: Text.Wrap
                                    }

                                    Label {
                                        text: qsTr("Estimated Feedline Loss")
                                        font.pixelSize: 12
                                        font.bold: true
                                        color: win.mutedColor
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        color: theme.background
                                        border.color: win.borderColor
                                        border.width: 1
                                        radius: Math.max(4, win.cardRadius - 2)

                                        ListView {
                                            anchors.fill: parent
                                            anchors.margins: 8
                                            clip: true
                                            spacing: 4
                                            model: backend.cableLosses
                                            delegate: RowLayout {
                                                required property var modelData
                                                width: ListView.view.width
                                                height: 28
                                                spacing: 8

                                                Label {
                                                    Layout.preferredWidth: 72
                                                    text: modelData.band
                                                    font.bold: true
                                                }
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: modelData.freqMHz.toFixed(1) + " MHz"
                                                    color: win.mutedColor
                                                }
                                                Label {
                                                    text: modelData.lossDb.toFixed(2) + " dB"
                                                    font.bold: true
                                                    color: modelData.highLoss ? win.warnColor : win.goodColor
                                                }
                                            }
                                        }

                                        Label {
                                            anchors.centerIn: parent
                                            visible: backend.cableLosses.length === 0
                                            text: qsTr("Connect coax to Port 1 and click Measure Cable")
                                            color: win.mutedColor
                                            font.pixelSize: 12
                                        }
                                    }
                                }
                            }

                            // Right Card: Coax Z0 & VF Test
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 45
                                Layout.fillHeight: true
                                color: win.surfaceColor
                                border.color: win.borderColor
                                border.width: 1
                                radius: win.cardRadius

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 16
                                    spacing: 12

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Label { text: qsTr("Coax Z0 & VF Test"); font.pixelSize: 16; font.bold: true }
                                        Label {
                                            Layout.fillWidth: true
                                            text: qsTr("Two-step OPEN + SHORT impedance characterization")
                                            font.pixelSize: 12
                                            color: win.mutedColor
                                            wrapMode: Text.Wrap
                                        }
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: coaxStatusLbl.implicitHeight + 16
                                        color: theme.background
                                        border.color: win.borderColor
                                        border.width: 1
                                        radius: Math.max(4, win.cardRadius - 2)

                                        Label {
                                            id: coaxStatusLbl
                                            anchors.fill: parent
                                            anchors.margins: 8
                                            text: backend.coaxStatusText
                                            font.pixelSize: 12
                                            wrapMode: Text.Wrap
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        AccentButton {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 38
                                            text: qsTr("1. Capture OPEN")
                                            enabled: backend.connected && !backend.sweeping
                                            onClicked: backend.captureCoaxOpen()
                                        }

                                        AccentButton {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 38
                                            text: qsTr("2. Capture SHORT")
                                            enabled: backend.connected && !backend.sweeping && backend.coaxTestStep >= 1
                                            onClicked: backend.captureCoaxShort()
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Label {
                                            Layout.fillWidth: true
                                            text: qsTr("Known length (for VF):")
                                            font.pixelSize: 12
                                            color: win.mutedColor
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            SubtleButton {
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 34
                                                text: backend.coaxKnownLengthM > 0.0
                                                          ? backend.coaxKnownLengthM.toFixed(2) + " m"
                                                          : qsTr("Set length\u2026")
                                                onClicked: coaxLenDialog.open()
                                            }

                                            SubtleButton {
                                                Layout.preferredHeight: 34
                                                text: qsTr("Reset")
                                                onClicked: backend.startCoaxTest()
                                            }
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        MetricCard {
                                            Layout.fillWidth: true
                                            label: qsTr("Characteristic Z0")
                                            value: backend.coaxZ0Text
                                            valueColor: theme.accent
                                        }

                                        MetricCard {
                                            Layout.fillWidth: true
                                            label: qsTr("Velocity Factor")
                                            value: backend.coaxVfText
                                        }
                                    }

                                    Item { Layout.fillHeight: true }
                                }
                            }
                        }
                    }
                }

                // -------------------------------------------------------------
                // Page 5: Guided SOL Calibration Wizard
                // -------------------------------------------------------------
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 14

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: qsTr("1-Port SOL Calibration")
                                font.pixelSize: 22
                                font.bold: true
                            }
                            Label {
                                text: qsTr("Calibrate Port 1 with Open, Short, and 50 \u03A9 Load standards")
                                font.pixelSize: 12
                                color: win.mutedColor
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 16

                            // Left Column: Calibration Ranges List
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 48
                                Layout.fillHeight: true
                                color: win.surfaceColor
                                border.color: win.borderColor
                                border.width: 1
                                radius: win.cardRadius

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 8

                                    Label {
                                        text: qsTr("Calibration Ranges")
                                        font.pixelSize: 13
                                        font.bold: true
                                        color: win.mutedColor
                                    }

                                    ListView {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        clip: true
                                        spacing: 8
                                        model: backend.calRanges
                                        delegate: Rectangle {
                                            id: calRow
                                            required property var modelData
                                            readonly property bool selected: backend.calRangeIndex === modelData.index && backend.calStep > 0
                                            width: ListView.view.width
                                            height: 76
                                            radius: Math.max(4, win.cardRadius - 2)
                                            color: theme.background
                                            border.color: selected ? theme.accent : win.borderColor
                                            border.width: selected ? 2 : 1

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.margins: 10
                                                spacing: 8

                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 3

                                                    Label {
                                                        Layout.fillWidth: true
                                                        text: calRow.modelData.name
                                                        font.bold: true
                                                        font.pixelSize: 14
                                                        elide: Text.ElideRight
                                                    }

                                                    RowLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 8
                                                        Label {
                                                            text: calRow.modelData.startMHz.toFixed(1) + " \u2013 " + calRow.modelData.stopMHz.toFixed(0) + " MHz"
                                                            font.pixelSize: 11
                                                            color: win.mutedColor
                                                        }
                                                        Label {
                                                            text: calRow.modelData.calibrated ? qsTr("CAL OK") : qsTr("UNCALIBRATED")
                                                            font.pixelSize: 10
                                                            font.bold: true
                                                            color: calRow.modelData.calibrated ? win.goodColor : win.mutedColor
                                                        }
                                                    }

                                                    Label {
                                                        visible: calRow.modelData.calibrated && calRow.modelData.timestamp !== ""
                                                        Layout.fillWidth: true
                                                        text: calRow.modelData.timestamp
                                                        font.pixelSize: 10
                                                        color: win.mutedColor
                                                        elide: Text.ElideRight
                                                    }
                                                }

                                                SubtleButton {
                                                    Layout.preferredHeight: 32
                                                    text: qsTr("Start")
                                                    font.pixelSize: 12
                                                    topPadding: 2
                                                    bottomPadding: 2
                                                    onClicked: backend.startCalibration(calRow.modelData.index)
                                                }

                                                SubtleButton {
                                                    visible: calRow.modelData.calibrated
                                                    Layout.preferredHeight: 32
                                                    text: qsTr("Delete")
                                                    font.pixelSize: 12
                                                    topPadding: 2
                                                    bottomPadding: 2
                                                    onClicked: backend.deleteCalibration(calRow.modelData.index)
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // Right Column: Guided Wizard Panel
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 52
                                Layout.fillHeight: true
                                color: win.surfaceColor
                                border.color: win.borderColor
                                border.width: 1
                                radius: win.cardRadius

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 18
                                    spacing: 16

                                    // Stepper Pills
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Repeater {
                                            model: [
                                                { step: 1, label: qsTr("1. OPEN") },
                                                { step: 2, label: qsTr("2. SHORT") },
                                                { step: 3, label: qsTr("3. LOAD") }
                                            ]
                                            delegate: Rectangle {
                                                required property var modelData
                                                readonly property bool isCurrent: backend.calStep === modelData.step
                                                readonly property bool isDone: backend.calStep > modelData.step
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 32
                                                radius: 6
                                                color: isCurrent ? theme.accent
                                                                 : (isDone ? Qt.rgba(win.goodColor.r, win.goodColor.g, win.goodColor.b, 0.2) : theme.background)
                                                border.color: isCurrent ? theme.accent : (isDone ? win.goodColor : win.borderColor)
                                                border.width: 1

                                                Label {
                                                    anchors.centerIn: parent
                                                    text: modelData.label
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                    color: isCurrent ? theme.accentForeground : (isDone ? win.goodColor : win.mutedColor)
                                                }
                                            }
                                        }
                                    }

                                    // Visual PORT 1 Diagram & Step Instruction
                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: wizardInner.implicitHeight + 32
                                        color: theme.background
                                        border.color: backend.calStep >= 1 && backend.calStep <= 3 ? theme.accent : win.borderColor
                                        border.width: 1
                                        radius: win.cardRadius

                                        ColumnLayout {
                                            id: wizardInner
                                            anchors.fill: parent
                                            anchors.margins: 16
                                            spacing: 12

                                            Label {
                                                Layout.fillWidth: true
                                                text: backend.calStep === 1 ? qsTr("Step 1/3: Leave PORT 1 OPEN")
                                                    : backend.calStep === 2 ? qsTr("Step 2/3: Connect SHORT to PORT 1")
                                                    : backend.calStep === 3 ? qsTr("Step 3/3: Connect 50 \u03A9 LOAD to PORT 1")
                                                    : backend.calStep === 4 ? qsTr("Calibration Complete")
                                                    : qsTr("Select a range to calibrate")
                                                font.pixelSize: 18
                                                font.bold: true
                                                color: backend.calStep === 4 ? win.goodColor : theme.foreground
                                                wrapMode: Text.Wrap
                                            }

                                            // Port 1 Schematic Visual
                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 10

                                                Rectangle {
                                                    Layout.preferredHeight: 42
                                                    implicitWidth: port1Lbl.implicitWidth + 24
                                                    radius: 6
                                                    color: win.surfaceColor
                                                    border.color: win.borderColor
                                                    border.width: 1
                                                    Label {
                                                        id: port1Lbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("LiteVNA PORT 1")
                                                        font.bold: true
                                                        font.pixelSize: 12
                                                    }
                                                }

                                                Label {
                                                    text: "\u2500\u2500\u25B6"
                                                    font.pixelSize: 16
                                                    font.bold: true
                                                    color: theme.accent
                                                }

                                                Rectangle {
                                                    Layout.fillWidth: true
                                                    Layout.preferredHeight: 42
                                                    radius: 6
                                                    color: backend.calStep === 4
                                                               ? Qt.rgba(win.goodColor.r, win.goodColor.g, win.goodColor.b, 0.2)
                                                               : (backend.calStep >= 1 ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16) : win.surfaceColor)
                                                    border.color: backend.calStep === 4 ? win.goodColor : (backend.calStep >= 1 ? theme.accent : win.borderColor)
                                                    border.width: 1

                                                    Label {
                                                        anchors.centerIn: parent
                                                        text: backend.calStep === 1 ? qsTr("OPEN STANDARD")
                                                            : backend.calStep === 2 ? qsTr("SHORT STANDARD")
                                                            : backend.calStep === 3 ? qsTr("50 \u03A9 LOAD STANDARD")
                                                            : backend.calStep === 4 ? qsTr("SAVED & ACTIVE")
                                                            : qsTr("IDLE")
                                                        font.bold: true
                                                        font.pixelSize: 12
                                                        color: backend.calStep === 4 ? win.goodColor : theme.foreground
                                                    }
                                                }
                                            }

                                            // Calibration Standard Visual Picture
                                            CalStandardCard {
                                                visible: backend.calStep >= 1 && backend.calStep <= 3
                                                Layout.fillWidth: true
                                                kind: Math.max(0, Math.min(2, backend.calStep - 1))
                                                active: true
                                            }

                                            ColumnLayout {
                                                visible: backend.calStep === 0 || backend.calStep === 4
                                                Layout.fillWidth: true
                                                spacing: 8

                                                CalStandardCard { Layout.fillWidth: true; kind: 0; active: false; implicitHeight: 84 }
                                                CalStandardCard { Layout.fillWidth: true; kind: 1; active: false; implicitHeight: 84 }
                                                CalStandardCard { Layout.fillWidth: true; kind: 2; active: false; implicitHeight: 84 }
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                text: backend.calProgressText
                                                font.pixelSize: 12
                                                color: win.mutedColor
                                                wrapMode: Text.Wrap
                                            }
                                        }
                                    }

                                    // Warning Banner
                                    Rectangle {
                                        Layout.fillWidth: true
                                        visible: backend.calWarning !== ""
                                        implicitHeight: calWarnLbl.implicitHeight + 16
                                        color: Qt.rgba(win.badColor.r, win.badColor.g, win.badColor.b, 0.14)
                                        border.color: win.badColor
                                        border.width: 1
                                        radius: Math.max(4, win.cardRadius - 2)

                                        Label {
                                            id: calWarnLbl
                                            anchors.fill: parent
                                            anchors.margins: 8
                                            text: backend.calWarning
                                            color: win.badColor
                                            font.pixelSize: 12
                                            wrapMode: Text.Wrap
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        AccentButton {
                                            Layout.preferredHeight: 40
                                            Layout.minimumWidth: 140
                                            text: backend.sweeping ? qsTr("Capturing\u2026") : qsTr("Capture Step")
                                            enabled: backend.connected && !backend.sweeping && backend.calStep >= 1 && backend.calStep <= 3
                                            onClicked: backend.captureCalStep()
                                        }

                                        SubtleButton {
                                            Layout.preferredHeight: 40
                                            text: qsTr("Cancel")
                                            enabled: backend.calStep >= 1 && backend.calStep <= 3
                                            onClicked: backend.cancelCalibration()
                                        }
                                    }

                                    Item { Layout.fillHeight: true }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // Band Picker Dialog (B)
    // =========================================================================
    Dialog {
        id: bandDialog
        objectName: "bandDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Select Band")
        Material.roundedScale: theme.radius
        standardButtons: Dialog.Close
        background: Rectangle {
            color: theme.background
            border.color: win.borderColor
            border.width: 1
            radius: win.cardRadius
        }

        Item {
            implicitWidth: 500
            implicitHeight: 420
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            ListView {
                anchors.fill: parent
                clip: true
                spacing: 4
                model: backend.bandNames
                delegate: Rectangle {
                    id: bandRow
                    required property var modelData
                    readonly property bool isCurrent: backend.bandIndex === modelData.index
                    width: ListView.view.width
                    height: 38
                    radius: Math.min(6, win.cardRadius)
                    color: isCurrent ? win.borderColor : (bHover.containsMouse ? win.surfaceColor : "transparent")

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 10

                        Label {
                            Layout.preferredWidth: 130
                            text: bandRow.modelData.name
                            font.bold: bandRow.isCurrent
                            color: bandRow.isCurrent ? theme.accent : theme.foreground
                            elide: Text.ElideRight
                        }

                        Label {
                            Layout.preferredWidth: 84
                            text: bandRow.modelData.group
                            font.pixelSize: 11
                            color: win.mutedColor
                        }

                        Label {
                            Layout.fillWidth: true
                            text: win.formatMHz(bandRow.modelData.loMHz) + " \u2013 " + win.formatMHz(bandRow.modelData.hiMHz) + " MHz"
                            font.pixelSize: 12
                            color: win.mutedColor
                            horizontalAlignment: Text.AlignRight
                        }
                    }

                    MouseArea {
                        id: bHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            backend.selectBand(bandRow.modelData.index)
                            bandDialog.close()
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // Direct Frequency Entry Dialog (F)
    // =========================================================================
    Dialog {
        id: freqDialog
        objectName: "freqDialog"
        property bool forTune: false
        anchors.centerIn: Overlay.overlay
        modal: true
        title: forTune ? qsTr("Set Tune Frequency (MHz)") : qsTr("Set Target Frequency (MHz)")
        Material.roundedScale: theme.radius
        standardButtons: Dialog.Ok | Dialog.Cancel
        background: Rectangle {
            color: theme.background
            border.color: win.borderColor
            border.width: 1
            radius: win.cardRadius
        }
        onOpened: {
            var current = forTune ? backend.tuneFreqMHz : backend.targetFreqMHz
            freqField.text = win.formatMHz(current)
            freqField.forceActiveFocus()
            freqField.selectAll()
        }
        onAccepted: {
            var val = parseFloat(freqField.text.replace(",", "."))
            if (isFinite(val) && val > 0) {
                if (forTune)
                    backend.setTuneFreqMHz(val)
                else
                    backend.setTargetFreqMHz(val)
            }
        }

        ColumnLayout {
            implicitWidth: 320
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            TextField {
                id: freqField
                Layout.fillWidth: true
                placeholderText: qsTr("Frequency in MHz (e.g. 14.175)")
                onAccepted: freqDialog.accept()
            }
        }
    }

    // =========================================================================
    // Coax Known Length Dialog
    // =========================================================================
    Dialog {
        id: coaxLenDialog
        objectName: "coaxLenDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Known Coax Length (meters)")
        Material.roundedScale: theme.radius
        standardButtons: Dialog.Ok | Dialog.Cancel
        background: Rectangle {
            color: theme.background
            border.color: win.borderColor
            border.width: 1
            radius: win.cardRadius
        }
        onOpened: {
            coaxLenField.text = backend.coaxKnownLengthM > 0 ? backend.coaxKnownLengthM.toFixed(2) : ""
            coaxLenField.forceActiveFocus()
            coaxLenField.selectAll()
        }
        onAccepted: {
            var trimmed = coaxLenField.text.trim()
            if (trimmed === "") {
                backend.setCoaxKnownLengthM(0.0)
                return
            }
            var val = parseFloat(trimmed.replace(",", "."))
            if (isFinite(val) && val >= 0)
                backend.setCoaxKnownLengthM(val)
        }

        ColumnLayout {
            implicitWidth: 320
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            TextField {
                id: coaxLenField
                Layout.fillWidth: true
                placeholderText: qsTr("Length in meters (0 to clear)")
                onAccepted: coaxLenDialog.accept()
            }
        }
    }

    // =========================================================================
    // Keyboard Shortcuts Overlay (?)
    // =========================================================================
    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: win.borderColor
            border.width: 1
            radius: win.cardRadius
        }

        ColumnLayout {
            spacing: 10
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Keyboard Shortcuts")
                font.pixelSize: 16
                font.bold: true
            }

            Repeater {
                model: [
                    { keys: "Space", action: qsTr("Sweep / Start-Stop / Capture") },
                    { keys: "1 \u2013 6", action: qsTr("Switch workspace mode") },
                    { keys: "[ / ]", action: qsTr("Previous / next band") },
                    { keys: "B", action: qsTr("Open band picker") },
                    { keys: "M", action: qsTr("Cycle sub-mode (Band / CW / SSB / FM)") },
                    { keys: "F", action: qsTr("Enter target or tune frequency") },
                    { keys: "\u2190 / \u2192", action: qsTr("Nudge target or step tune frequency") },
                    { keys: "S", action: qsTr("Cycle tune step size") },
                    { keys: "T", action: qsTr("Toggle Demo simulator") },
                    { keys: "C", action: qsTr("Connect / reconnect LiteVNA 64") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 84
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        text: modelData.action
                    }
                }
            }
        }
    }
}
