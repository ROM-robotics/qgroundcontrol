import QtQuick

import QGroundControl

/// Registers an active VideoOutput's QVideoSink with the VR bridge so the
/// companion app can mirror QGC's Video View through shared memory.
Item {
    id:         root
    visible:    false

    property var  sourceVideoOutput: null
    property bool active:            true
    property var  _registeredSink:   null

    function _currentSink() {
        return root.sourceVideoOutput ? root.sourceVideoOutput.videoSink : null
    }

    function _sync() {
        if (!root.active) {
            if (root._registeredSink) {
                VRBridgeController.releaseVideoSourceSink(root)
                BynCatchStatus.setVideoSink(null, root)
                root._registeredSink = null
            }
            return
        }
        const sink = root._currentSink()
        if (!sink) {
            if (root._registeredSink) {
                VRBridgeController.releaseVideoSourceSink(root)
                BynCatchStatus.setVideoSink(null, root)
                root._registeredSink = null
            }
            return
        }
        if (sink !== root._registeredSink) {
            VRBridgeController.setVideoSourceSink(sink, root)
            root._registeredSink = sink
        }
        // Keep re-registering with BynCatchStatus: its QPointer<QVideoSink>
        // can become null if the video view replaces or destroys its sink.
        BynCatchStatus.setVideoSink(sink, root)
    }

    Component.onCompleted: Qt.callLater(root._sync)
    Component.onDestruction: {
        if (root._registeredSink) {
            VRBridgeController.releaseVideoSourceSink(root)
            BynCatchStatus.setVideoSink(null, root)
            root._registeredSink = null
        }
    }
    onSourceVideoOutputChanged: Qt.callLater(root._sync)
    onActiveChanged: root._sync()

    Timer {
        interval:    200
        repeat:      true
        running:     root.active
        onTriggered: root._sync()
    }
}
