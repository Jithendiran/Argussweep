// The value of a reading with its rules: private values stay hidden until asked for, protected ones offer to unlock.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

RowLayout {
    id: root
    property string value
    property int status
    property bool isPrivate
    property bool expanded: false
    property bool alignLeft: false
    property bool quiet: false   // only the lock: something above already says what to do
    property bool strong: false
    property bool revealed: false
    readonly property bool locked: status === 2 && !Session.admin.unlocked
    readonly property string spoken: isPrivate && !revealed ? i18n("hidden") : locked ? i18n("locked") : value

    // Another device or process hides them again.
    onIsPrivateChanged: revealed = false
    spacing: Kirigami.Units.smallSpacing

    Item { Layout.fillWidth: true; visible: root.locked && !root.alignLeft }
    LockButton {
        visible: root.locked
        named: !root.quiet
    }
    PlainLabel {
        Layout.fillWidth: true
        visible: !root.locked
        text: root.isPrivate && !root.revealed ? "••••••"
              : root.status === 2 ? i18n("Not available")   // unlocked, and Linux still does not give it
              : root.value
        horizontalAlignment: root.alignLeft ? Text.AlignLeft : Text.AlignRight
        elide: root.expanded ? Text.ElideNone : Text.ElideMiddle
        wrapMode: root.expanded ? Text.WrapAnywhere : Text.NoWrap
        color: root.status === 0 ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
        font.features: {"tnum": 1}
        font.weight: root.strong && root.status === 0 ? Font.DemiBold : Font.Normal
    }
    Controls.ToolButton {
        visible: root.isPrivate
        display: Controls.ToolButton.IconOnly
        icon.name: root.revealed ? "password-show-off" : "password-show-on"
        text: root.revealed ? i18n("Hide") : i18n("Show")
        onClicked: root.revealed = !root.revealed
        Layout.preferredHeight: Sizes.unit * 1.2
        Layout.preferredWidth: Sizes.unit * 1.4
        Layout.rightMargin: -Kirigami.Units.smallSpacing
    }
}
