// The views of a page, one beside the other.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

ColumnLayout {
    id: root
    required property list<string> titles
    property int current: 0
    signal chosen(int index)

    spacing: Kirigami.Units.smallSpacing
    Flow {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Repeater {
            model: root.titles
            Pill {
                required property int index
                required property string modelData
                objectName: "pageTab"
                text: modelData
                checked: root.current === index
                Accessible.role: Accessible.PageTab
                onClicked: root.chosen(index)
            }
        }
    }
    Kirigami.Separator { Layout.fillWidth: true; opacity: 0.6 }
}
