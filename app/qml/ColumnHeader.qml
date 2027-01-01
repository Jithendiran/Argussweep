// A heading that sorts the list below it.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Controls.AbstractButton {
    id: root
    property bool active: false
    property bool descending: false
    property bool alignLeft: false
    property string help   // what the column counts, shown under the pointer

    implicitHeight: Sizes.unit * 2
    rightPadding: alignLeft ? 0 : Kirigami.Units.smallSpacing * 2
    leftPadding: alignLeft ? Kirigami.Units.smallSpacing * 2 : 0
    hoverEnabled: true
    Controls.ToolTip.visible: help !== "" && hovered && !down
    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    Controls.ToolTip.text: help
    activeFocusOnTab: true
    Accessible.role: Accessible.ColumnHeader
    Accessible.name: text
    Accessible.description: active ? (descending ? i18n("Sorted from high to low") : i18n("Sorted from low to high")) : i18n("Click to sort")

    background: Rectangle {
        visible: root.hovered || root.visualFocus
        color: Qt.alpha(Kirigami.Theme.textColor, 0.06)
        radius: Kirigami.Units.cornerRadius
    }
    // The arrow stands on the side away from the values, so that the text stays in line with them.
    contentItem: RowLayout {
        spacing: Kirigami.Units.smallSpacing
        layoutDirection: root.alignLeft ? Qt.RightToLeft : Qt.LeftToRight
        Item { Layout.fillWidth: true }
        Kirigami.Icon {
            visible: root.active
            implicitWidth: Kirigami.Units.iconSizes.small
            implicitHeight: implicitWidth
            source: root.descending ? "arrow-down" : "arrow-up"
        }
        PlainLabel {
            Layout.fillWidth: false
            Layout.maximumWidth: implicitWidth + 1
            Layout.minimumWidth: 0
            text: root.text
            font: Kirigami.Theme.smallFont
            color: root.active ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
            elide: Text.ElideRight
        }
    }
}
