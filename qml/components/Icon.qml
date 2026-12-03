import QtQuick
import Pierr

// A tinted icon from icons/ (IconProvider draws it in the color).
Image {
    property string name
    property color color: Theme.text
    property int size: 24
    width: size
    height: size
    sourceSize: Qt.size(size * Screen.devicePixelRatio, size * Screen.devicePixelRatio)
    source: name ? Theme.icon(name, color) : ""
    smooth: true
}
