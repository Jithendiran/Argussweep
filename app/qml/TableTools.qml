// Beside the title of a table of programs: the filter, one row for each app or process, and the choice of columns.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

RowLayout {
    id: root
    required property ProcessTable table
    required property ProcessModel processes
    property bool groups: true
    property string placeholder
    property alias searchWidth: search.implicitWidth

    spacing: Kirigami.Units.largeSpacing
    PageSearch {
        id: search
        objectName: "tableFilter"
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
        objectName: "groupApps"
        visible: root.groups
        text: i18n("Group by app")
        checkable: true
        checked: Session.settings.grouped
        onToggled: Session.settings.grouped = checked
    }
    Controls.Button {
        objectName: "columnsButton"
        text: i18n("Columns")
        Accessible.role: Accessible.ButtonMenu
        onClicked: root.table.chooseColumns(this)
    }
}
