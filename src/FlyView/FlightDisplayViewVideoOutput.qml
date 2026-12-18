import QtQuick
import QtMultimedia

import QGroundControl
import QGroundControl.Toolbar

VideoOutput {
    id:             videoOutput
    objectName: "videoContent"

    // True when this is the active primary video output mirrored to the VR companion.
    property bool vrVideoActive: true

    // Do NOT set `orientation` here — VideoOutput composes orientation on top of the
    // QVideoFrame's own rotation()/mirrored() metadata that qgcqvideosink forwards from
    // GstVideoOrientationMeta. Setting it would double-rotate any stream with orientation tags.

    // videoFit enum: 0=Fit Width, 1=Fit Height, 2=Fill, 3=No Crop. The container
    // handles fit-width/fit-height sizing; only Fill needs the cropping fillMode.
    fillMode: QGroundControl.settingsManager.videoSettings.videoFit.rawValue === 2
              ? VideoOutput.PreserveAspectCrop
              : VideoOutput.PreserveAspectFit

    Connections {
        target: QGroundControl.videoManager
        function onImageFileChanged(filename) {
            grabToImage(function(result) {
                if (!result.saveToFile(filename)) {
                    console.error('Error capturing video frame');
                }
            });
        }
    }

    BynDroneDetectionsOverlay {
        videoOutput: videoOutput
    }

    VRVideoSinkBinding {
        sourceVideoOutput: videoOutput
        active:            videoOutput.vrVideoActive
    }
}
