// {type: "NoteBlock", title, text, open, action, page, tab}: an explanation to unfold. `action`: a button that opens `page`.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    id: root
    required property var def
    required property var page
    inset: Kirigami.Units.largeSpacing
    contentItem: Fold {
        title: root.def.title
        open: root.def.open ?? false
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            PlainLabel {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                text: root.def.text
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
            }
            Controls.Button {
                visible: root.def.action !== undefined
                text: root.def.action ?? ""
                onClicked: applicationWindow().open(root.def.page, {tab: root.def.tab ?? 0})
            }
        }
    }
}
