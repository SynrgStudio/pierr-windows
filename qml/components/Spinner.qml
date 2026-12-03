import QtQuick
import QtQuick.Shapes
import Pierr

// A loading arc.
Item {
    id: spinner
    property bool running: true
    width: 56
    height: 56
    opacity: running ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 200 } }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        RotationAnimator on rotation { from: 0; to: 360; duration: 900; loops: Animation.Infinite; running: spinner.visible }
        ShapePath {
            id: arc
            // 4 px at the full 56 px, thinner when small (2 px at 16).
            readonly property real radius: (Math.min(spinner.width, spinner.height) - strokeWidth) / 2
            strokeColor: Theme.accent
            strokeWidth: Math.max(2, Math.round(Math.min(spinner.width, spinner.height) / 14))
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc { centerX: spinner.width / 2; centerY: spinner.height / 2; radiusX: arc.radius; radiusY: arc.radius; startAngle: 0; sweepAngle: 270 }
        }
    }
}
