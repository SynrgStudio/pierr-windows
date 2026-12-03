pragma Singleton
import QtQuick

// The Android app's colors and type scale (Pierr on Compose used the same).
QtObject {
    readonly property color bg: "#07080B"
    readonly property color surface: "#111318"
    readonly property color surfaceHigh: "#1A1D24"
    readonly property color surfaceHighest: "#242832"
    readonly property color outline: "#1FFFFFFF"
    readonly property color outlineStrong: "#33FFFFFF"
    readonly property color accent: "#7DD3FC"
    readonly property color accentDeep: "#38BDF8"
    readonly property color accentHover: "#A5E1FD"
    readonly property color accentInk: "#04131C"
    readonly property color accentContainer: "#0C3A52"
    readonly property color text: "#F4F6FA"
    readonly property color textDim: "#A6AEBB"
    readonly property color textFaint: "#6B7380"
    readonly property color gold: "#FACC15"
    readonly property color good: "#4ADE80"
    readonly property color warn: "#FB923C"
    readonly property color error: "#F87171"
    readonly property color glass: "#1FFFFFFF"
    readonly property color glassHover: "#33FFFFFF"

    // Type scale: [size, weight, letter spacing]
    readonly property var displaySmall: ({ size: 34, weight: 800, spacing: -0.8 })
    readonly property var headlineMedium: ({ size: 28, weight: 800, spacing: -0.6 })
    readonly property var headlineSmall: ({ size: 22, weight: 700, spacing: -0.3 })
    readonly property var titleLarge: ({ size: 19, weight: 700, spacing: -0.2 })
    readonly property var titleMedium: ({ size: 16, weight: 600, spacing: -0.1 })
    readonly property var titleSmall: ({ size: 14, weight: 600, spacing: 0 })
    readonly property var bodyLarge: ({ size: 15, weight: 400, spacing: 0 })
    readonly property var bodyMedium: ({ size: 14, weight: 400, spacing: 0 })
    readonly property var bodySmall: ({ size: 12, weight: 400, spacing: 0 })
    readonly property var labelLarge: ({ size: 14, weight: 600, spacing: 0 })
    readonly property var labelMedium: ({ size: 12, weight: 600, spacing: 0.1 })
    readonly property var labelSmall: ({ size: 11, weight: 600, spacing: 0.2 })

    readonly property int gutter: 32

    function icon(name, color) {
        return "image://icon/" + name + "?" + (color === undefined ? "#F4F6FA" : String(color).toUpperCase())
    }
    function img(path, size) { return App.image(path || "", size) }
}
