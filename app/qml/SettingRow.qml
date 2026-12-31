// One setting: its name and an explanation, with the control at the end of the line.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

ColumnLayout {
    id: root
    property string title
    property string explanation
    default property alias control: holder.data

    Layout.fillWidth: true
    spacing: Kirigami.Units.largeSpacing * 1.5
    Kirigami.Separator { Layout.fillWidth: true; opacity: 0.6 }
    RowLayout {
        spacing: Sizes.unit
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            PlainLabel { Layout.fillWidth: true; text: root.title; wrapMode: Text.Wrap; font.weight: Font.Medium }
            SmallLabel { Layout.fillWidth: true; visible: text !== ""; text: root.explanation; wrapMode: Text.Wrap }
        }
        RowLayout { id: holder }
    }
}
