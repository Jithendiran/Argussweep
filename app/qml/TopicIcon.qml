// The icon of a part of the computer, on a patch of its colour. With `type`, the icon of that very thing.
import QtQuick
import org.kde.kirigami as Kirigami

Rectangle {
    id: root
    property string topic
    property string type   // of Hardware.looks, or empty
    readonly property var look: Hardware.looks[type] ?? null
    readonly property string glyph: look?.glyph ?? topic
    readonly property color tone: Tones.of(look?.tone ?? topic)
    property real size: Kirigami.Units.iconSizes.medium

    implicitWidth: size
    implicitHeight: size
    radius: size * 0.3
    color: Qt.alpha(tone, Tones.dark ? 0.2 : 0.14)
    Kirigami.Icon {
        anchors.centerIn: parent
        width: Math.round(root.size * 0.62)
        height: width
        source: root.glyph === "" ? "" : Hardware.iconName(root.glyph)
    }
}
