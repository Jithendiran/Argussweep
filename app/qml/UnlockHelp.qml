// Shown when "Unlock" cannot work: the helper that reads protected details is not installed.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

AppDialog {
    id: root
    title: i18n("One step before the first unlock")
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        PlainLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: i18n("Protected details are read by a small helper that runs as the administrator. It comes with the installed package, and this computer does not have it yet.")
        }
        PlainLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: command.text !== "" ? i18n("Run this once in a terminal, then click Unlock again:")
                                      : i18n("Install the package of this app, then click Unlock again.")
        }
        RowLayout {
            visible: command.text !== ""
            spacing: Kirigami.Units.largeSpacing
            Controls.TextArea {
                id: command
                Layout.fillWidth: true
                readOnly: true
                wrapMode: TextEdit.WrapAnywhere   // all of it must be readable before one runs it
                text: Session.installCommand
                font.family: "monospace"
            }
            Controls.Button {
                icon.name: "edit-copy"
                Layout.alignment: Qt.AlignTop
                text: copied.running ? i18n("Copied") : i18n("Copy")
                onClicked: {
                    command.selectAll();
                    command.copy();
                    copied.restart();
                }
                Timer { id: copied; interval: 2000 }
            }
        }
    }
}
