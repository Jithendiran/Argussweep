// A value one can read from across the room: the number large, its unit small.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

RowLayout {
    id: root
    property string text
    property real magnify: 2
    property bool alignRight: false
    readonly property var parts: /^([-−\d.,\s]*\d)\s*([^·]*)$/.exec(text)  // not for several numbers in one text

    spacing: Kirigami.Units.smallSpacing
    Accessible.role: Accessible.StaticText
    Accessible.name: text

    Item { visible: root.alignRight && root.parts !== null; Layout.fillWidth: true }
    PlainLabel {
        id: number
        objectName: "bigValue"
        Layout.fillWidth: root.parts === null
        horizontalAlignment: root.alignRight ? Text.AlignRight : Text.AlignLeft
        text: root.parts === null ? root.text : root.parts[1]
        elide: Text.ElideRight
        font.pointSize: Kirigami.Theme.defaultFont.pointSize * (root.parts === null ? Math.min(root.magnify, 1.4) : root.magnify)
        font.weight: Font.DemiBold
    }
    PlainLabel {
        Layout.alignment: Qt.AlignBaseline
        visible: text !== ""
        text: root.parts === null ? "" : root.parts[2]
        color: Kirigami.Theme.disabledTextColor
        font.pointSize: Kirigami.Theme.defaultFont.pointSize * Math.max(1, root.magnify * 0.5)
    }
    Item { visible: !root.alignRight && root.parts !== null; Layout.fillWidth: true }
}
