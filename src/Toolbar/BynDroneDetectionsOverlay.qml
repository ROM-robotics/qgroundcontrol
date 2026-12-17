pragma ComponentBehavior: Bound

import QtQuick

Item {
    id: root

    property var videoOutput: null

    anchors.fill: parent
    clip: true
    visible: detector.active

    BynDroneDetector {
        id: detector
        active: BynCatchStatus.running
        videoSink: root.videoOutput ? root.videoOutput.videoSink : null
    }

    Repeater {
        model: detector.detections

        delegate: Rectangle {
            required property var modelData

            readonly property rect content: root.videoOutput
                                                    ? root.videoOutput.contentRect
                                                    : Qt.rect(0, 0, root.width, root.height)

            x:          content.x + modelData.x * content.width
            y:          content.y + modelData.y * content.height
            width:      modelData.width * content.width
            height:     modelData.height * content.height
            color:      "transparent"
            border.color: "lime"
            border.width: 2
            antialiasing: true
        }
    }
}
