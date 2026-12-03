import QtQuick
import Pierr

Rectangle {
    property alias text: label.text
    property alias textColor: label.color
    implicitWidth: label.implicitWidth + 14
    implicitHeight: 22
    radius: 6
    color: "#1FFFFFFF"
    Label {
        id: label
        anchors.centerIn: parent
        style: Theme.labelSmall
        color: Theme.textDim
    }
}
