// A heading that opens and closes what is below it. The content is made when it is opened and gone when it is closed, so
// that what nobody looks at takes neither memory nor time.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

ColumnLayout {
    id: root
    property string title
    property string side        // at the end of the line
    property bool open: false
    default property Component content
    signal toggled

    Layout.fillWidth: true
    spacing: Kirigami.Units.smallSpacing
    Controls.AbstractButton {
        id: heading
        objectName: "fold"
        Layout.fillWidth: true
        text: root.title
        hoverEnabled: true
        activeFocusOnTab: true
        topPadding: Kirigami.Units.smallSpacing * 1.5
        bottomPadding: topPadding
        leftPadding: Kirigami.Units.smallSpacing
        rightPadding: Kirigami.Units.smallSpacing
        Accessible.role: Accessible.Button
        Accessible.name: root.title
        Accessible.description: root.open ? i18n("Click to fold away.") : i18n("Folded away. Click to show.")
        onClicked: {
            root.open = !root.open;
            root.toggled();
        }
        background: Rectangle {
            visible: heading.hovered || heading.visualFocus
            color: Qt.alpha(Kirigami.Theme.textColor, 0.06)
            radius: Kirigami.Units.cornerRadius
        }
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Icon {
                implicitWidth: Kirigami.Units.iconSizes.small
                implicitHeight: implicitWidth
                source: "arrow-right"
                rotation: root.open ? 90 : 0
                Behavior on rotation { NumberAnimation { duration: Kirigami.Units.shortDuration } }
            }
            PlainLabel {
                Layout.fillWidth: true
                text: root.title
                elide: Text.ElideRight
                font.weight: Font.DemiBold
            }
            SmallLabel { visible: text !== ""; text: root.side }
        }
    }
    Loader {
        Layout.fillWidth: true
        active: root.open
        visible: active
        sourceComponent: root.content
    }
}
