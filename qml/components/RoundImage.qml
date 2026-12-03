import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Pierr

// An image clipped to rounded corners (or a circle), on a placeholder color.
Item {
    id: root
    property string source
    property real radius: 12
    property color placeholder: Theme.surfaceHigh
    property int fillMode: Image.PreserveAspectCrop
    readonly property bool ready: image.status === Image.Ready

    Rectangle { anchors.fill: parent; radius: root.radius; color: root.placeholder }
    Image {
        id: image
        anchors.fill: parent
        source: root.source
        sourceSize: Qt.size(root.width * Screen.devicePixelRatio, root.height * Screen.devicePixelRatio)
        fillMode: root.fillMode
        asynchronous: true
        smooth: true
        mipmap: true
        visible: false
    }
    MultiEffect {
        anchors.fill: parent
        source: image
        maskEnabled: true
        maskSource: mask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
        opacity: image.status === Image.Ready ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
    }
    Item {
        id: mask
        anchors.fill: parent
        layer.enabled: true
        layer.smooth: true
        visible: false
        Rectangle { anchors.fill: parent; radius: root.radius }
    }
}
