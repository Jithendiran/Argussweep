// Something only the administrator may see. A click asks for the password. `named`: with the word beside the lock.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Controls.AbstractButton {
    id: root
    property bool named: true

    text: i18n("Unlock")
    enabled: !Session.admin.asking
    hoverEnabled: true
    leftPadding: named ? Kirigami.Units.largeSpacing : Kirigami.Units.smallSpacing
    rightPadding: leftPadding
    topPadding: 2
    bottomPadding: 2
    onClicked: Session.admin.unlock()
    Controls.ToolTip.visible: hovered
    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    Controls.ToolTip.text: i18n("Only the administrator may see this. Click to unlock.")
    background: Rectangle {
        radius: height / 2
        color: Qt.alpha(Kirigami.Theme.textColor, root.hovered || root.visualFocus ? 0.14 : root.named ? 0.07 : 0)
    }
    contentItem: RowLayout {
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Icon {
            implicitWidth: Kirigami.Units.iconSizes.small
            implicitHeight: implicitWidth
            source: Hardware.iconName(root.named ? "unlock" : "lock")
            isMask: true
            color: root.hovered ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
        }
        SmallLabel {
            visible: root.named
            text: root.text
            color: Kirigami.Theme.textColor
        }
    }
}
