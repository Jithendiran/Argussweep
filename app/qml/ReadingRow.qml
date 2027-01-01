// One line: label, value, and an explanation when asked for.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Controls.AbstractButton {
    id: root

    required property string label
    required property string value
    required property int status
    required property bool isPrivate
    required property string help
    required property string source
    property bool expanded: false
    property alias quiet: reading.quiet
    property bool part: false  // one of the parts of the line above: set in under it

    hoverEnabled: true
    leftPadding: Kirigami.Units.largeSpacing * (part ? 3.5 : 1.5)
    rightPadding: Kirigami.Units.largeSpacing * 1.5
    topPadding: Kirigami.Units.smallSpacing * 1.5
    bottomPadding: topPadding
    onClicked: expanded = !expanded
    Accessible.name: label + ": " + reading.spoken
    Accessible.description: help

    background: Rectangle {
        color: Qt.alpha(Kirigami.Theme.textColor, root.expanded ? 0.07 : root.hovered || root.visualFocus ? 0.05 : 0)
        radius: Kirigami.Units.cornerRadius
    }
    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            PlainLabel {
                Layout.fillWidth: true
                Layout.minimumWidth: Sizes.unit * 6
                text: root.label
                elide: Text.ElideRight
                color: Kirigami.Theme.disabledTextColor
            }
            ReadingValue {
                id: reading
                Layout.maximumWidth: root.width * 0.62
                value: root.value
                status: root.status
                isPrivate: root.isPrivate
                expanded: root.expanded
            }
        }
        SmallLabel {
            Layout.fillWidth: true
            visible: root.expanded
            text: root.help + (root.source === "" ? "" : "\n" + i18nc("where a value comes from", "Source: %1", root.source))
            wrapMode: Text.Wrap
        }
    }
}
