import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls
import QGroundControl.FactControls


RowLayout {
    id:     _root
    spacing: 0

    property bool showIndicator: true

    property real fontPointSize: ScreenTools.largeFontPointSize
    property var  activeVehicle: QGroundControl.multiVehicleManager.activeVehicle
    BynCatchController {
        id: bynCatch
        activeVehicle: _root.activeVehicle
    }

    QGCPopupDialogFactory {
        id: bynCatchDialogFactory
        dialogComponent: bynCatchDialogComponent
    }

    Component {
        id: bynCatchDialogComponent

        BynCatchConfirmDialog {
            radiusM:           bynCatch.radiusM
            turns:             bynCatch.turns
            speedMps:          bynCatch.speedMps
            failsafeTimeoutMin: bynCatch.failsafeTimeoutMin
            positionSearch:     bynCatch.positionSearch

            onConfirmed: function(newRadiusM, newTurns, newFailsafeTimeoutMin, newPositionSearch) {
                bynCatch.radiusM = newRadiusM
                bynCatch.turns = newTurns
                bynCatch.failsafeTimeoutMin = newFailsafeTimeoutMin
                bynCatch.positionSearch = newPositionSearch
                bynCatch.start()
            }
        }
    }

    QGCLabel {
        text: bynCatch.caught
                  ? qsTr("BYN Catch CAUGHT")
                  : (bynCatch.running
                     ? (bynCatch.positionSearch
                        ? qsTr("BYN Catch (Position)")
                        : qsTr("BYN Catch %1/%2").arg(Math.min(bynCatch.turnsCompleted, bynCatch.turns).toFixed(1)).arg(bynCatch.turns))
                     : "")
        visible: bynCatch.running || bynCatch.caught
        font.pointSize: ScreenTools.smallFontPointSize
        Layout.alignment: Qt.AlignVCenter
    }

    property var    _editFieldWidth:        ScreenTools.defaultFontPixelWidth * 13
    property Fact   _mpcLandSpeedFact:      controller.getParameterFact(-1, "MPC_LAND_SPEED", false)
    property Fact   _precisionLandingFact:  controller.getParameterFact(-1, "RTL_PLD_MD", false)

    FactPanelController { id: controller }

    RowLayout {
        id:         rowLayout
        spacing:    0
        height:     parent.height

        QGCColoredImage {
            id:         flightModeIcon
            width:      ScreenTools.defaultFontPixelWidth * 2
            height:     ScreenTools.defaultFontPixelHeight * 0.75
            fillMode:   Image.PreserveAspectFit
            mipmap:     true
            color:      qgcPal.text
            source:     "/qmlimages/FlightModesComponentIcon.png"
            Layout.alignment:   Qt.AlignVCenter
        }

        Item {
            Layout.preferredWidth:  ScreenTools.defaultFontPixelWidth / 2
            height:                 1
        }

        QGCLabel {
            text:               activeVehicle ? activeVehicle.flightMode : qsTr("N/A", "No data to display")
            font.pointSize:     fontPointSize
            Layout.alignment:   Qt.AlignCenter

            MouseArea {
                anchors.fill:   parent
                onClicked:      indicatorDrawer.open()
            }
        }
    }

    Drawer {
        id:             indicatorDrawer
        y:              ScreenTools.toolbarHeight
        width:          mainLayout.width + (ScreenTools.defaultFontPixelWidth * 2)
        height:         mainWindow.height - y
        visible:        false
        modal:          true
        focus:          true
        dragMargin:     0
        closePolicy:    Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color:      QGroundControl.globalPalette.window
            opacity:    0.75
        }

        Row {
            id:                 mainLayout
            anchors.margins:    ScreenTools.defaultFontPixelWidth
            anchors.top:        parent.top
            anchors.left:       parent.left
            anchors.bottom:     parent.bottom
            spacing:            ScreenTools.defaultFontPixelWidth * 2

            // Mode list
            QGCFlickable {
                anchors.top:        parent.top
                anchors.bottom:     parent.bottom
                width:              modeColumn.width
                contentHeight:      modeColumn.height

                ColumnLayout {
                    id:         modeColumn
                    spacing:    ScreenTools.defaultFontPixelWidth / 2

                    Repeater {
                        model: {
                            var modes = activeVehicle ? activeVehicle.flightModes.slice() : []
                            var hasBynCatch = false
                            for (var i = 0; i < modes.length; i++) {
                                if (modes[i] === "BYN Catch") {
                                    hasBynCatch = true
                                    break
                                }
                            }
                            if (!hasBynCatch) {
                                modes.push("BYN Catch")
                            }
                            return modes
                        }

                        QGCButton {
                            text:               modelData
                            Layout.fillWidth:   true
                            enabled: (modelData !== "BYN Catch") ? true : bynCatch.canActivate()

                            onClicked: {
                                if (modelData === "BYN Catch") {
                                    indicatorDrawer.close()
                                    bynCatchDialogFactory.open()
                                } else {
                                    activeVehicle.flightMode = text
                                    indicatorDrawer.close()
                                }
                            }
                        }
                    }
                }
            }

            // Settings
            ColumnLayout {
                width:      ScreenTools.defaultFontPixelWidth * 50
                spacing:    ScreenTools.defaultFontPixelWidth / 2

                RowLayout {
                    Layout.fillWidth: true

                    QGCLabel { Layout.fillWidth: true; text: qsTr("RTL Altitude") }
                    FactTextField {
                        fact:                   controller.getParameterFact(-1, "RTL_RETURN_ALT")
                        Layout.minimumWidth:    _editFieldWidth
                    }
                }

                RowLayout {
                    Layout.fillWidth:   true
                    visible:            _mpcLandSpeedFact && controller.vehicle && !controller.vehicle.fixedWing

                    QGCLabel { Layout.fillWidth: true; text: qsTr("Land Descent Rate:") }
                    FactTextField {
                        fact:                   _mpcLandSpeedFact
                        Layout.minimumWidth:    _editFieldWidth
                    }
                }

                RowLayout {
                    Layout.fillWidth:   true
                    visible:            _precisionLandingFact

                    QGCLabel { Layout.fillWidth: true; text: qsTr("Precision Landing") }
                    FactComboBox {
                        fact:                   _precisionLandingFact
                        indexModel:             false
                        sizeToContents:         true
                    }
                }
            }
        }
    }
}
