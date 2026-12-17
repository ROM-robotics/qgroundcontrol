pragma ComponentBehavior: Bound

import QtQuick

Item {
    id: root

    property var videoOutput: null

    anchors.fill: parent
    clip: true
    visible: BynCatchStatus.running && root.videoOutput !== null

    readonly property rect contentRect: root.videoOutput
                                              ? root.videoOutput.contentRect
                                              : Qt.rect(0, 0, root.width, root.height)
    readonly property bool hasContent: contentRect.width > 0 && contentRect.height > 0

    function _isVideoOutputActive() {
        if (!root.videoOutput) {
            return false
        }
        let item = root.videoOutput
        while (item) {
            if (item.visible === false) {
                return false
            }
            item = item.parent
        }
        return true
    }

    function _syncVideoSink() {
        if (!BynCatchStatus.running) {
            return
        }
        if (root._isVideoOutputActive() && root.videoOutput.videoSink) {
            BynCatchStatus.setVideoSink(root.videoOutput.videoSink, root)
        }
    }

    function _mapImageRect(box) {
        if (!box || !root.hasContent) {
            return Qt.rect(0, 0, 0, 0)
        }
        return Qt.rect(
            root.contentRect.x + box.x * root.contentRect.width,
            root.contentRect.y + box.y * root.contentRect.height,
            box.width * root.contentRect.width,
            box.height * root.contentRect.height)
    }

    function _selectDetection(mouseX, mouseY) {
        if (!root.hasContent) {
            return null
        }
        const imageX = (mouseX - root.contentRect.x) / root.contentRect.width
        const imageY = (mouseY - root.contentRect.y) / root.contentRect.height
        if (imageX < 0 || imageX > 1 || imageY < 0 || imageY > 1) {
            return null
        }

        let selected = null
        let bestArea = Number.MAX_VALUE
        const detections = BynCatchStatus.detections
        for (let i = 0; i < detections.length; ++i) {
            const box = detections[i]
            if (!box || box.width <= 0 || box.height <= 0) {
                continue
            }
            if (imageX < box.x || imageX > box.x + box.width ||
                    imageY < box.y || imageY > box.y + box.height) {
                continue
            }
            const area = box.width * box.height
            if (area < bestArea) {
                bestArea = area
                selected = box
            }
        }
        return selected
    }

    Component.onCompleted: _syncVideoSink()
    Component.onDestruction: {
        if (BynCatchStatus.running) {
            BynCatchStatus.setVideoSink(null, root)
        }
    }

    onVideoOutputChanged: {
        if (BynCatchStatus.running) {
            _syncVideoSink()
        }
    }

    Connections {
        target: BynCatchStatus
        function onRunningChanged() {
            if (BynCatchStatus.running) {
                root._syncVideoSink()
            } else {
                BynCatchStatus.setVideoSink(null, root)
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        enabled: BynCatchStatus.running && !BynCatchStatus.tracking
        onClicked: function(mouse) {
            const selected = root._selectDetection(mouse.x, mouse.y)
            if (selected) {
                BynCatchStatus.beginTracking(
                    BynCatchStatus.frameSequence,
                    selected.x, selected.y, selected.width, selected.height)
            }
        }
    }

    Repeater {
        model: BynCatchStatus.tracking ? [] : BynCatchStatus.detections

        delegate: Rectangle {
            required property var modelData

            readonly property rect boxRect: root._mapImageRect(modelData)

            x:          boxRect.x
            y:          boxRect.y
            width:      boxRect.width
            height:     boxRect.height
            color:      "transparent"
            border.color: "lime"
            border.width: 2
            antialiasing: true
            visible:    BynCatchStatus.running && !BynCatchStatus.tracking
        }
    }

    Rectangle {
        id: trackedOverlay

        readonly property var box: BynCatchStatus.trackedBox
        readonly property rect boxRect: root._mapImageRect(box)

        x:          boxRect.x
        y:          boxRect.y
        width:      boxRect.width
        height:     boxRect.height
        color:      "transparent"
        border.color: BynCatchStatus.trackingLost ? Qt.rgba(1, 0, 0, 0.55) : "red"
        border.width: 2
        antialiasing: true
        visible:    BynCatchStatus.running && BynCatchStatus.tracking &&
                    box && box.width > 0 && box.height > 0
    }
}
