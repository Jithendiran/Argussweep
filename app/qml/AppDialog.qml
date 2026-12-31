// Every popup of the app: a question, a note, "About". The same width, and the same room around the text and the buttons.
import QtQuick
import org.kde.kirigami as Kirigami

Kirigami.PromptDialog {
    id: root
    readonly property real room: Kirigami.Units.gridUnit

    contentPadding: room
    contentBottomPadding: Kirigami.Units.largeSpacing
    preferredWidth: Kirigami.Units.gridUnit * 24
    maximumWidth: Kirigami.Units.gridUnit * 26

    // Kirigami gives the buttons less room than this text has; the two would not stand in line.
    property var footerRoom: Binding {
        target: root.footer
        property: "padding"
        value: root.room
    }
}
