// Lengths that grow with the desktop's font. Kirigami's grid unit is a fixed 18 pixels, which fits the usual font only:
// with a larger one, numbers would be cut off.
pragma Singleton
import QtQuick
import org.kde.kirigami as Kirigami

QtObject {
    id: root

    readonly property FontMetrics metrics: FontMetrics { font: Kirigami.Theme.defaultFont }
    // About the height of a line of text. Exactly Kirigami's unit with KDE's usual font.
    readonly property real wanted: Math.max(Kirigami.Units.gridUnit, Math.floor(metrics.height))
    // A moment later, never during the change itself: other sizes can show or hide columns, and Kirigami does not allow
    // items to be made or deleted while it tells all of them about a new font (the app would crash).
    property real unit: Kirigami.Units.gridUnit
    onWantedChanged: Qt.callLater(() => root.unit = root.wanted)
    Component.onCompleted: unit = wanted
}
