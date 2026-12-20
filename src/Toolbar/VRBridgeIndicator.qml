import QtQuick

import QGroundControl
import QGroundControl.Controls

Item {
    id:                     control
    objectName:             "toolbar_vrBridgeIndicator"
    visible:                VRBridgeController.available
    width:                  vrRow.implicitWidth
    height:                 parent ? parent.height : ScreenTools.toolbarHeight

    QGCPalette { id: qgcPal; colorGroupEnabled: parent ? parent.enabled : true }

    QGCPopupDialogFactory {
        id:                 vrBridgeDialogFactory
        dialogComponent:    vrBridgeDialogComponent
    }

    Component {
        id: vrBridgeDialogComponent

        VRBridgeDialog {}
    }

    readonly property color _stateColor: {
        if (!VRBridgeController.processRunning) {
            return qgcPal.colorGrey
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

    Row {
        id:                     vrRow
        anchors.verticalCenter: parent.verticalCenter
        spacing:                ScreenTools.defaultFontPixelWidth * 0.4

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width:                  ScreenTools.defaultFontPixelWidth * 0.7
            height:                 width
            radius:                 width / 2
            color:                  control._stateColor
        }

        QGCLabel {
            anchors.verticalCenter: parent.verticalCenter
            text:                   qsTr("VR")
            font.bold:              true
            font.pointSize:         ScreenTools.smallFontPointSize
            color:                  qgcPal.text
        }
    }

    MouseArea {
        anchors.fill:   parent
        onClicked: {
            VRBridgeController.refreshHostSettings()
            vrBridgeDialogFactory.open()
        }
    }
}
