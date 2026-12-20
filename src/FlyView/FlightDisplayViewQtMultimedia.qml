import QtQuick
import QtMultimedia

import QGroundControl.Toolbar

VideoOutput {
    id:             videoOutput
    anchors.fill:   parent
    fillMode:       VideoOutput.PreserveAspectCrop

    BynDroneDetectionsOverlay {
        videoOutput: videoOutput
    }

    VRVideoSinkBinding {
        sourceVideoOutput: videoOutput
        active:            true
    }
}
