// The icon of an app from the desktop's theme, or one of our own for what is no app: Linux, services, plain programs.
import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: root
    property string name   // of the theme, a file, or "glyph:NAME"
    property real size: Kirigami.Units.iconSizes.smallMedium
    readonly property string glyph: name === "" ? "program" : name.startsWith("glyph:") ? name.slice(6) : ""

    implicitWidth: size
    implicitHeight: size
    TopicIcon {
        anchors.centerIn: parent
        visible: root.glyph !== ""
        topic: root.glyph
        size: root.size
    }
    Kirigami.Icon {
        anchors.fill: parent
        visible: root.glyph === ""
        source: visible ? root.name : ""
        fallback: "application-x-executable"
    }
}
