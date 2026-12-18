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
                root._registeredSink = null
            }
            return
        }
        const sink = root._currentSink()
        if (!sink) {
            if (root._registeredSink) {
                VRBridgeController.releaseVideoSourceSink(root)
                root._registeredSink = null
            }
            return
        }
        if (sink !== root._registeredSink) {
            VRBridgeController.setVideoSourceSink(sink, root)
            root._registeredSink = sink
        }
    }

    Component.onCompleted: Qt.callLater(root._sync)
    Component.onDestruction: {
        if (root._registeredSink) {
            VRBridgeController.releaseVideoSourceSink(root)
            root._registeredSink = null
        }
    }
    onSourceVideoOutputChanged: Qt.callLater(root._sync)
    onActiveChanged: root._sync()

    Timer {
        interval:   100
        repeat:     true
        running:    root.active && root._registeredSink === null
        onTriggered: root._sync()
    }
}
