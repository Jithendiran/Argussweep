// At the top of every page: whether protected details are open, for how long, and the button that changes it.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

RowLayout {
    id: root
    objectName: "accessBar"
    readonly property bool unlocked: Session.admin.unlocked
    readonly property int seconds: Session.admin.secondsLeft

    spacing: Kirigami.Units.largeSpacing
    SmallLabel {
        visible: !root.narrow
        // The place of the longer text is kept, so that the counting numbers move nothing.
        Layout.minimumWidth: root.unlocked ? widest.advanceWidth : 0
        horizontalAlignment: Text.AlignRight
        font.features: {"tnum": 1}
        text: root.unlocked ? i18nc("minutes and seconds", "Unlocked · %1 remaining", Math.floor(root.seconds / 60) + ":" + String(root.seconds % 60).padStart(2, "0"))
                            : i18n("Standard access")
        TextMetrics {
            id: widest
            font: Kirigami.Theme.smallFont
            text: i18nc("minutes and seconds", "Unlocked · %1 remaining", "10:00")
        }
    }
    readonly property bool narrow: applicationWindow().width < Sizes.unit * 34
    Controls.Button {
        objectName: "accessButton"
        text: root.unlocked ? i18n("Lock") : i18n("Unlock")
        icon.name: Hardware.iconName(root.unlocked ? "lock" : "unlock")
        // In a narrow window only the sign, so that the title of the page is not cut off.
        display: root.narrow ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
        enabled: !Session.admin.asking
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        Controls.ToolTip.text: root.unlocked ? i18n("Hide protected details again")
                                             : i18n("Show drive use and details of processes that are not yours. Asks for the administrator password.")
        onClicked: root.unlocked ? Session.admin.lock() : Session.admin.unlock()
    }
}
