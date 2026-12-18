import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

QGCPopupDialog {
    id:         root
    title:      qsTr("Meta VR QGC Bridge")
    buttons:    0

    readonly property real _margin:     ScreenTools.defaultFontPixelWidth / 2
    readonly property real _fieldWidth: ScreenTools.defaultFontPixelWidth * 34
    readonly property color _luxuryBlue:     "#0B1F3A"
    readonly property color _luxuryBlueText: "#FFFFFF"

    QGCPalette { id: qgcPal }

    function _applyFields() {
        VRBridgeController.executablePath = executableField.text
        VRBridgeController.configPath = configField.text
        VRBridgeController.videoUri = videoUriField.text
        VRBridgeController.videoPipeline = videoPipelineField.text
    }

    function _statusColor() {
        if (!VRBridgeController.processRunning) {
            return VRBridgeController.state === "error" ? qgcPal.colorRed : qgcPal.text
        }
        if (VRBridgeController.state === "running") {
            return qgcPal.colorGreen
        }
        if (VRBridgeController.state === "error") {
            return qgcPal.colorRed
        }
        if (VRBridgeController.state === "stopped") {
            return qgcPal.colorYellow
        }
        return qgcPal.colorOrange
    }

    Component.onCompleted: VRBridgeController.refreshHostSettings()

    ColumnLayout {
        spacing: root._margin

        GridLayout {
            columns:        2
            rowSpacing:     root._margin
            columnSpacing:  root._margin

            QGCLabel { text: qsTr("Status:") }
            QGCLabel {
                Layout.fillWidth:   true
                wrapMode:           Text.WordWrap
                text:               VRBridgeController.statusSummary
                color:              root._statusColor()
            }

            QGCLabel { text: qsTr("State:") }
            QGCLabel {
                Layout.fillWidth:   true
                wrapMode:           Text.WordWrap
                text:               VRBridgeController.state + (VRBridgeController.message.length > 0 ? " — " + VRBridgeController.message : "")
            }

            QGCLabel { text: qsTr("Runtime:"); visible: VRBridgeController.runtime.length > 0 }
            QGCLabel {
                Layout.fillWidth:   true
                wrapMode:           Text.WordWrap
                visible:            VRBridgeController.runtime.length > 0
                text:               VRBridgeController.runtime + (VRBridgeController.system.length > 0 ? " / " + VRBridgeController.system : "") + (VRBridgeController.session.length > 0 ? " / " + VRBridgeController.session : "")
            }

            QGCLabel { text: qsTr("MAVLink:") }
            QGCLabel {
                Layout.fillWidth:   true
                text:               VRBridgeController.mavlinkLink ? qsTr("Linked (%1 ms)").arg(VRBridgeController.mavlinkAgeMs.toFixed(0)) : qsTr("No telemetry")
                color:              VRBridgeController.mavlinkLink ? qgcPal.colorGreen : qgcPal.text
            }

            QGCLabel { text: qsTr("WiVRn:"); visible: VRBridgeController.wivrnStatus.length > 0 }
            QGCLabel {
                Layout.fillWidth:   true
                wrapMode:           Text.WordWrap
                visible:            VRBridgeController.wivrnStatus.length > 0
                text:               VRBridgeController.wivrnStatus
            }

            QGCLabel { text: qsTr("Video:") }
            QGCLabel {
                Layout.fillWidth:   true
                wrapMode:           Text.WordWrap
                text:               VRBridgeController.videoState.length > 0 ? VRBridgeController.videoState : qsTr("—")
            }

            QGCLabel { text: qsTr("FPS:") }
            QGCLabel {
                Layout.fillWidth:   true
                text:               qsTr("%1 VR / %2 video").arg(VRBridgeController.fps.toFixed(1)).arg(VRBridgeController.videoFps.toFixed(1))
            }
        }

        QGCLabel {
            Layout.fillWidth:   true
            wrapMode:           Text.WordWrap
            visible:            VRBridgeController.forwardingWarning.length > 0
            color:              qgcPal.warningText
            text:               qsTr("MAVLink listen: %1. %2").arg(VRBridgeController.mavlinkListen).arg(VRBridgeController.forwardingWarning)
        }

        QGCLabel {
            Layout.fillWidth:   true
            wrapMode:           Text.WordWrap
            visible:            VRBridgeController.forwardingWarning.length === 0
            text:               qsTr("MAVLink listen: %1").arg(VRBridgeController.mavlinkListen)
        }

        GridLayout {
            columns:        2
            rowSpacing:     root._margin
            columnSpacing:  root._margin

            QGCLabel { text: qsTr("Executable:") }
            QGCTextField {
                id:                     executableField
                Layout.preferredWidth:  root._fieldWidth
                text:                   VRBridgeController.executablePath
                placeholderText:        qsTr("/path/to/meta-vr-qgcs")
                onEditingFinished:      VRBridgeController.executablePath = text
            }

            QGCLabel { text: qsTr("Profile (optional):") }
            QGCTextField {
                id:                     configField
                Layout.preferredWidth:  root._fieldWidth
                text:                   VRBridgeController.configPath
                placeholderText:        qsTr("profiles/app.yaml")
                onEditingFinished:      VRBridgeController.configPath = text
            }

            QGCLabel { text: qsTr("Video source:") }
            QGCComboBox {
                id:                     videoSourceCombo
                Layout.preferredWidth:  root._fieldWidth
                model:                  [qsTr("QGC Video View"), qsTr("Direct stream (URI / pipeline)")]
                currentIndex:           VRBridgeController.videoSourceMode === "direct" ? 1 : 0
                onActivated: function(index) {
                    VRBridgeController.videoSourceMode = index === 1 ? "direct" : "qgc"
                }
            }

            QGCLabel { text: qsTr("Video URI:") }
            QGCTextField {
                id:                     videoUriField
                Layout.preferredWidth:  root._fieldWidth
                enabled:                VRBridgeController.videoSourceMode === "direct"
                opacity:                enabled ? 1.0 : 0.5
                text:                   VRBridgeController.videoUri
                placeholderText:        qsTr("rtsp://... (empty uses QGC RTSP URL)")
                onEditingFinished:      VRBridgeController.videoUri = text
            }

            QGCLabel { text: qsTr("Video pipeline:") }
            QGCTextField {
                id:                     videoPipelineField
                Layout.preferredWidth:  root._fieldWidth
                enabled:                VRBridgeController.videoSourceMode === "direct"
                opacity:                enabled ? 1.0 : 0.5
                text:                   VRBridgeController.videoPipeline
                placeholderText:        qsTr("GStreamer prefix (optional, overrides URI)")
                onEditingFinished:      VRBridgeController.videoPipeline = text
            }
        }

        QGCCheckBox {
            id:                 autoStartWivrnCheckBox
            Layout.fillWidth:   true
            text:               qsTr("Auto-start WiVRn server if not running")
            checked:            VRBridgeController.autoStartWivrn
            onToggled:          VRBridgeController.autoStartWivrn = checked
        }

        QGCLabel {
            Layout.fillWidth:   true
            wrapMode:           Text.WordWrap
            visible:            VRBridgeController.videoSourceMode === "qgc"
            text:               qsTr("VR mirrors the active QGC Video View (UVC, RTSP, or UDP receiver) through shared memory: %1").arg(VRBridgeController.videoShmPath)
        }

        QGCLabel {
            Layout.fillWidth:   true
            wrapMode:           Text.WordWrap
            visible:            VRBridgeController.lastError.length > 0
            color:              qgcPal.warningText
            text:               VRBridgeController.lastError
        }

        RowLayout {
            Layout.fillWidth:   true
            spacing:            root._margin

            QGCButton {
                text:            qsTr("Start VR")
                primary:         true
                backgroundColor: root._luxuryBlue
                textColor:       root._luxuryBlueText
                enabled:         !VRBridgeController.sessionRunning &&
                                 VRBridgeController.state !== "starting" &&
                                 VRBridgeController.state !== "starting-session"
                onClicked: {
                    root._applyFields()
                    VRBridgeController.start()
                }
            }

            QGCButton {
                text:            qsTr("Stop VR")
                backgroundColor: root._luxuryBlue
                textColor:       root._luxuryBlueText
                enabled:         VRBridgeController.processRunning && VRBridgeController.state !== "stopped"
                onClicked: {
                    root._applyFields()
                    VRBridgeController.stop()
                }
            }

            QGCButton {
                text:            qsTr("Recenter")
                backgroundColor: root._luxuryBlue
                textColor:       root._luxuryBlueText
                enabled:         VRBridgeController.processRunning
                onClicked:       VRBridgeController.recenter()
            }

            QGCButton {
                text:            qsTr("Refresh")
                backgroundColor: root._luxuryBlue
                textColor:       root._luxuryBlueText
                enabled:         VRBridgeController.processRunning
                onClicked:       VRBridgeController.refreshStatus()
            }

            Item {
                Layout.fillWidth: true
            }

            QGCButton {
                text:            qsTr("Close")
                backgroundColor: root._luxuryBlue
                textColor:       root._luxuryBlueText
                onClicked:       root.close()
            }
        }
    }
}
