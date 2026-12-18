import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

QGCPopupDialog {
    id:         root
    title:      qsTr("BYN Catch")
    buttons:    0

    property real radiusM:           200
    property int  turns:             1
    property real speedMps:          1
    property int  failsafeTimeoutMin: 10
    property bool positionSearch:    false

    signal confirmed(real radiusM, int turns, int failsafeTimeoutMin, bool positionSearch)

    readonly property real _margin:     ScreenTools.defaultFontPixelWidth / 2
    readonly property real _fieldWidth: ScreenTools.defaultFontPixelWidth * 15
    readonly property color _luxuryBlue:     "#0B1F3A"
    readonly property color _luxuryBlueText: "#FFFFFF"

    readonly property real _estimatedOrbitMin: {
        const radiusValue = Number(radiusField.text)
        const turnsValue = Number(turnsField.text)
        if (!isFinite(radiusValue) || !isFinite(turnsValue) || radiusValue <= 0 || turnsValue < 1 || root.speedMps <= 0) {
            return NaN
        }
        return (2 * Math.PI * radiusValue * turnsValue) / root.speedMps / 60.0
    }

    readonly property bool _failsafeBeforeComplete: {
        if (root.positionSearch) {
            return false
        }
        const failsafeValue = Number(failsafeField.text)
        if (!isFinite(failsafeValue) || failsafeValue < 1 || !isFinite(root._estimatedOrbitMin)) {
            return false
        }
        return failsafeValue < root._estimatedOrbitMin
    }

    QGCPalette { id: qgcPal }

    function _confirmValues() {
        const radiusValue = Number(radiusField.text)
        const turnsValue = Number(turnsField.text)
        const failsafeValue = Number(failsafeField.text)

        if (!root.positionSearch) {
            if (!isFinite(radiusValue) || radiusValue <= 0) {
                errorLabel.text = qsTr("Radius must be greater than 0 m.")
                return false
            }
            if (!isFinite(turnsValue) || turnsValue < 1 || Math.floor(turnsValue) !== turnsValue) {
                errorLabel.text = qsTr("Turns must be a whole number of at least 1.")
                return false
            }
        }
        if (!isFinite(failsafeValue) || failsafeValue < 1 || Math.floor(failsafeValue) !== failsafeValue) {
            errorLabel.text = qsTr("Failsafe timeout must be a whole number of at least 1 minute.")
            return false
        }

        errorLabel.text = ""
        confirmed(root.positionSearch ? root.radiusM : radiusValue,
                  root.positionSearch ? root.turns : turnsValue,
                  failsafeValue,
                  root.positionSearch)
        return true
    }

    ColumnLayout {
        spacing: _margin

        QGCCheckBox {
            id:                 positionSearchCheckBox
            Layout.fillWidth:   true
            text:               qsTr("Position search (manual flight, no orbit)")
            checked:            root.positionSearch
            onToggled:          root.positionSearch = positionSearchCheckBox.checked
        }

        QGCLabel {
            Layout.fillWidth:   true
            wrapMode:           Text.WordWrap
            visible:            root.positionSearch
            text:               qsTr("Vehicle will not orbit. Fly manually in the current flight mode and click a detected target to start catch handoff. Failsafe timeout still triggers RTL.")
        }

        GridLayout {
            columns:       2
            rowSpacing:    ScreenTools.defaultDialogControlSpacing
            columnSpacing: ScreenTools.defaultDialogControlSpacing

            QGCLabel {
                text: qsTr("Orbit Radius (m)")
            }

            QGCTextField {
                id:                 radiusField
                Layout.preferredWidth: root._fieldWidth
                enabled:            !root.positionSearch
                opacity:            root.positionSearch ? 0.5 : 1.0
                text:               root.radiusM.toString()
                numericValuesOnly:  true
                validator:          DoubleValidator {
                    bottom: 0
                    locale: "C"
                    notation: DoubleValidator.StandardNotation
                }
            }

            QGCLabel {
                text: qsTr("Turns")
            }

            QGCTextField {
                id:                 turnsField
                Layout.preferredWidth: root._fieldWidth
                enabled:            !root.positionSearch
                opacity:            root.positionSearch ? 0.5 : 1.0
                text:               root.turns.toString()
                numericValuesOnly:  true
                validator:          IntValidator {
                    bottom: 1
                }
            }

            QGCLabel {
                text: qsTr("Failsafe Timeout (min)")
            }

            QGCTextField {
                id:                 failsafeField
                Layout.preferredWidth: root._fieldWidth
                text:               root.failsafeTimeoutMin.toString()
                numericValuesOnly:  true
                validator:          IntValidator {
                    bottom: 1
                }
            }
        }

        QGCLabel {
            id:               errorLabel
            Layout.fillWidth: true
            wrapMode:         Text.WordWrap
            color:            qgcPal.warningText
            visible:          text.length > 0
        }

        QGCLabel {
            Layout.fillWidth: true
            wrapMode:         Text.WordWrap
            color:            qgcPal.warningText
            visible:          root._failsafeBeforeComplete
            text:             root._failsafeBeforeComplete
                ? qsTr("Warning: estimated orbit time is %1 min for %2 turn(s) at %3 m/s, which exceeds the %4 min failsafe timeout. Failsafe may return home before the requested turns complete.")
                    .arg(root._estimatedOrbitMin.toFixed(1))
                    .arg(Number(turnsField.text))
                    .arg(root.speedMps)
                    .arg(Number(failsafeField.text))
                : ""
        }

        RowLayout {
            Layout.fillWidth: true
            spacing:          root._margin

            Item {
                Layout.fillWidth: true
            }

            QGCButton {
                text:            qsTr("Cancel")
                backgroundColor: root._luxuryBlue
                textColor:       root._luxuryBlueText
                onClicked:       root.close()
            }

            QGCButton {
                text:            qsTr("Confirm")
                primary:         true
                backgroundColor: root._luxuryBlue
                textColor:       root._luxuryBlueText
                onClicked: {
                    if (root._confirmValues()) {
                        root.close()
                    }
                }
            }
        }
    }
}
