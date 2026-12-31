// The lines of a list of readings. A new value changes only its own line.
import QtQuick
import QtQuick.Layouts
import io.github.jithendiran.Argussweep

ColumnLayout {
    id: root
    required property var model
    property bool quiet: false
    Layout.fillWidth: true
    spacing: 0
    Repeater {
        model: root.model
        ReadingRow {
            Layout.fillWidth: true
            quiet: root.quiet
        }
    }
}
