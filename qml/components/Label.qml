import QtQuick
import Pierr

// Text in one of the theme's styles: `Label { style: Theme.titleLarge; text: … }`.
Text {
    property var style: Theme.bodyMedium
    color: Theme.text
    font.pixelSize: style.size
    font.weight: style.weight
    font.letterSpacing: style.spacing
    elide: Text.ElideRight
    textFormat: Text.PlainText
}
