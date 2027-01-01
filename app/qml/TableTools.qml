// Beside the title of a table of programs: the filter, one row for each app or process, and the choice of columns.
// Where the three do not fit on one line, the filter has a line of its own: else they would stick out of the card.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

GridLayout {
    id: root
    required property ProcessTable table
    required property ProcessModel processes
    property bool groups: true
    property string placeholder
    property alias searchWidth: search.implicitWidth

    readonly property real buttons: (groups ? groupButton.implicitWidth + columnSpacing : 0) + columnsButton.implicitWidth
    readonly property bool narrow: width < Sizes.unit * 5 + columnSpacing + buttons
    columns: narrow ? 2 : 3
    columnSpacing: Kirigami.Units.largeSpacing
    rowSpacing: Kirigami.Units.largeSpacing
    // Its own widths, not those of the lines it happens to have: it must be able to get narrower, and wider again.
    Layout.minimumWidth: 0
    Layout.preferredWidth: Math.min(search.implicitWidth, Sizes.unit * 13) + columnSpacing + buttons
    PageSearch {
        id: search
        objectName: "tableFilter"
        Layout.columnSpan: root.narrow ? 2 : 1
        Layout.fillWidth: true
        Layout.maximumWidth: Sizes.unit * 13
        Layout.minimumWidth: Sizes.unit * 5
        placeholderText: root.placeholder
        results: root.table
        busy: root.table.menuOpen || applicationWindow().dialogOpen
        shown: root.processes.search
        onEdited: words => root.processes.search = words
    }
    Controls.Button {
        id: groupButton
        objectName: "groupApps"
        visible: root.groups
        text: i18n("Group by app")
        checkable: true
        checked: Session.settings.grouped
        onToggled: Session.settings.grouped = checked
    }
    Controls.Button {
        id: columnsButton
        objectName: "columnsButton"
        text: i18n("Columns")
        Accessible.role: Accessible.ButtonMenu
        onClicked: root.table.chooseColumns(this)
    }
}
