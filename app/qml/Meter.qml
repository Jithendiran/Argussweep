// How full something is, from 0 to 100.
import QtQuick
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Rectangle {
    id: root
    property real value: 0
    property color tone: Tones.blue

    implicitWidth: Sizes.unit * 6
    implicitHeight: 6
    radius: height / 2
    color: Qt.alpha(tone, 0.2)
    Accessible.role: Accessible.ProgressBar
    Accessible.name: Math.round(value) + "%"
    Rectangle {
        width: root.value <= 0 ? 0 : Math.max(height, root.width * Math.min(1, root.value / 100))
        height: parent.height
        radius: parent.radius
        color: root.tone
        Behavior on width { NumberAnimation { duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic } }
    }
}
