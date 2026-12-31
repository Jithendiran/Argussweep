// One choice of a few: tabs of the process panel, devices, filters.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Controls.AbstractButton {
    id: root
    property string glyph   // a small icon from the desktop theme
    checkable: true
    autoExclusive: true
    hoverEnabled: true
    leftPadding: Kirigami.Units.largeSpacing * 1.5
    rightPadding: leftPadding
    topPadding: Kirigami.Units.smallSpacing * 1.5
    bottomPadding: topPadding
    Accessible.role: Accessible.RadioButton

    contentItem: RowLayout {
        spacing: Kirigami.Units.smallSpacing * 1.5
        Kirigami.Icon {
            visible: root.glyph !== ""
            Layout.preferredWidth: Kirigami.Units.iconSizes.small
            Layout.preferredHeight: Kirigami.Units.iconSizes.small
            source: root.glyph
        }
        PlainLabel {
            Layout.fillWidth: true
            text: root.text
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            font.pointSize: root.font.pointSize
            color: root.checked ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
            font.weight: root.checked ? Font.DemiBold : Font.Normal
        }
    }
    background: Rectangle {
        radius: height / 2
        color: Qt.alpha(Kirigami.Theme.textColor, root.checked ? 0.14 : root.hovered ? 0.08 : 0.04)
        border.width: root.visualFocus ? 2 : 0
        border.color: Kirigami.Theme.focusColor
        Behavior on color { ColorAnimation { duration: Kirigami.Units.shortDuration } }
    }
}
