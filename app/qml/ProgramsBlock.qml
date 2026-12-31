// {type: "ProgramsBlock", table}: the programs that use this part of the computer. `table`: a name of Hardware.tables.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    id: root
    objectName: "programsBlock"
    required property var def
    required property var page
    readonly property var table: Hardware.tables[def.table]
    property bool all: false
    readonly property bool searching: programs.search.trim() !== ""
    readonly property int first: 8

    inset: Kirigami.Units.largeSpacing * 1.75

    ProcessModel {
        id: programs
        show: root.table.show ?? ProcessModel.Everything
        device: root.table.byDevice ? root.page.deviceId || "none" : ""
        grouped: root.table.grouped ?? Session.settings.grouped
        sortColumn: root.table.sort
        limit: root.all || root.searching ? 0 : root.first
        holdOrder: view.hovered || view.menuOpen
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        GridLayout {
            Layout.fillWidth: true
            columns: root.availableWidth < Sizes.unit * 36 ? 1 : 2
            columnSpacing: Kirigami.Units.largeSpacing
            rowSpacing: Kirigami.Units.largeSpacing
            CardTitle { text: root.table.title; subtitle: root.table.subtitle ?? "" }
            TableTools {
                table: view
                processes: programs
                groups: root.table.grouped === undefined
                placeholder: i18n("Filter")
            }
        }
        ProcessTable {
            id: view
            Layout.fillWidth: true
            name: root.def.table
            processes: programs
            columns: root.table.columns
            extra: root.table.extra ?? []
            // While a filter is typed it keeps the height it had, so that nothing below it moves. "Show all" lets it grow.
            property real resting: 0
            onImplicitHeightChanged: if (!root.searching) resting = implicitHeight
            scrolls: root.searching
            Layout.preferredHeight: scrolls ? resting : -1
            leastRows: root.all ? 1 : Math.min(root.first, Math.max(3, mostRows))
            property int mostRows: 0   // rows that go away for a moment leave their place empty
            property string lastDevice
            Connections {
                target: programs
                function onCountChanged() { view.mostRows = Math.max(view.mostRows, Math.min(root.first, programs.rowsTotal)); }
                function onOptionsChanged() {
                    if (programs.device !== view.lastDevice)
                        view.mostRows = 0;
                    view.lastDevice = programs.device;
                }
            }
            icons: root.table.icons ?? true
            emptyText: programs.search !== "" ? i18n("No program matches the filter") : root.table.empty ?? i18n("No program")
            Accessible.name: root.table.title
            onOpened: process => applicationWindow().inspectProcess(process)
        }
        Controls.Button {
            // During a search it is only invisible: its place stays, so that nothing on the page moves.
            property bool needed: false
            readonly property bool more: programs.rowsTotal > root.first
            // Follows `more`, except while a filter is typed.
            function update(): void { if (!root.searching) needed = more; }
            onMoreChanged: update()
            Component.onCompleted: update()
            Connections { target: root; function onSearchingChanged() { Qt.callLater(update); } }
            Layout.alignment: Qt.AlignHCenter
            flat: true
            visible: needed
            opacity: root.searching ? 0 : 1
            enabled: !root.searching
            text: root.all ? i18n("Show fewer") : i18n("Show all %1", programs.rowsTotal)
            onClicked: root.all = !root.all
        }
        LeftOut { visible: root.table.admin ?? false; count: programs.lockedCount }
    }
}
