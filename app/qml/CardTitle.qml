// The first lines of a card: what it shows, and one sentence about it.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

ColumnLayout {
    property alias text: title.text
    property alias subtitle: more.text
    Layout.fillWidth: true
    spacing: 0
    PlainLabel {
        id: title
        Layout.fillWidth: true
        elide: Text.ElideRight
        font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.1
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
    }
    SmallLabel {
        id: more
        Layout.fillWidth: true
        visible: text !== ""
        wrapMode: Text.Wrap
    }
}
