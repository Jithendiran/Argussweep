// The frame of the details at the side: what they are about, and the button that closes them.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Controls.Control {
    id: root
    property string title
    property string subtitle
    property string appIcon              // of an app; empty: none
    default property alias content: body.data
    signal dismissed

    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0
    Keys.onEscapePressed: dismissed()
    contentItem: ColumnLayout {
        id: body
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Sizes.unit
            spacing: Kirigami.Units.largeSpacing
            AppIcon {
                visible: root.appIcon !== ""
                name: root.appIcon
                size: Kirigami.Units.iconSizes.medium
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                PlainLabel {
                    objectName: "inspectorTitle"
                    Layout.fillWidth: true
                    text: root.title
                    elide: Text.ElideRight
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
                    font.weight: Font.DemiBold
                }
                SmallLabel { Layout.fillWidth: true; visible: text !== ""; text: root.subtitle; wrapMode: Text.Wrap }
            }
            Controls.Button {
                objectName: "closeInspector"
                Layout.alignment: Qt.AlignTop
                text: i18n("Close")
                onClicked: root.dismissed()
            }
        }
    }
}
