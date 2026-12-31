// What this program is, who made it, and where to report a problem.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

AppDialog {
    id: root
    readonly property var about: Session.aboutData
    standardButtons: Kirigami.Dialog.Close

    // One line: what it is at the left, the value at the right. The value can be selected and copied.
    component Fact: RowLayout {
        id: fact
        property string name
        property string value
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing
        PlainLabel { text: fact.name; color: Kirigami.Theme.disabledTextColor }
        Kirigami.SelectableLabel {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignRight
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.WrapAnywhere
            text: fact.value
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.gridUnit
        RowLayout {
            spacing: Kirigami.Units.gridUnit
            Image {
                Layout.preferredWidth: Kirigami.Units.iconSizes.huge
                Layout.preferredHeight: Kirigami.Units.iconSizes.huge
                source: "qrc:/io.github.jithendiran.Argussweep/logo/128.png"
                mipmap: true
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                PlainLabel { text: root.about.displayName; font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.7; font.weight: Font.Bold }
                PlainLabel { Layout.fillWidth: true; text: root.about.shortDescription; wrapMode: Text.Wrap; color: Kirigami.Theme.disabledTextColor }
            }
        }
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Fact { name: i18n("Version"); value: root.about.version }
            Fact { name: i18n("License"); value: i18n("GNU GPL v3 or later") }
            Fact { name: i18n("Author"); value: root.about.authors[0].name }
            Fact { name: i18n("Contact"); value: root.about.bugAddress }
        }
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Controls.Button { text: i18n("Project website"); onClicked: Qt.openUrlExternally(root.about.homepage) }
            Controls.Button { text: i18n("Report a problem"); onClicked: Qt.openUrlExternally(root.about.bugAddress) }
        }
    }
}
