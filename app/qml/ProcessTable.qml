// The processes, or those that use one part of the computer, as a table with sortable headings. The user can add and take
// away columns and drag their widths; both are remembered for each table by its `name`. As in a spreadsheet, the line at
// the right of a heading changes that column, the name too; what is left over stays empty at the right.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

ColumnLayout {
    id: root

    required property ProcessModel processes
    required property string name
    // In the order of their importance: in a narrow window the last ones are left out. Names of roles of the model.
    required property list<string> columns
    property list<string> extra: []         // the user can add these
    property list<string> available: Array.from(columns).concat(Array.from(extra))   // in the order they are shown in
    readonly property list<string> chosenColumns: Session.settings.columns[name] ?? []
    readonly property bool keepAll: chosenColumns.length > 0   // the user chose: none is left out, the table scrolls sideways
    property int leastRows: 1               // as high as this many rows, also with fewer
    // false: as high as its rows, for a page that scrolls as a whole.
    property bool scrolls: true
    property string emptyText: i18n("No process matches")
    property bool icons: true     // false when every row would have the same one
    property var chosen: null  // {pid, start} of the process whose details are open
    readonly property bool empty: list.count === 0 && Session.state === Session.Live && Session.processesKnown
    readonly property bool hovered: pointer.hovered
    readonly property alias menuOpen: menu.open
    signal opened(var process)

    readonly property real narrowest: Sizes.unit * 5
    readonly property real rowHeight: Sizes.unit * 2.1
    readonly property real side: Kirigami.Units.largeSpacing
    readonly property real barSpace: Sizes.unit
    // What the names get before any column. Less in a narrow table, so that the first column is in sight beside them.
    readonly property real nameWidth: Math.max(Sizes.unit * 6, Math.min(Sizes.unit * 11, width - barSpace - 2 * side - narrowest))
    // The columns in sight, as one text: the list made from it is new only when this changes, never because a width
    // did. A new list takes the headings away from under the pointer while a line is dragged.
    readonly property string shownNames: {
        if (keepAll)
            return Array.from(available).filter(name => chosenColumns.includes(name)).join(",");
        // As many as fit at their narrowest. The widths the user dragged are not counted: a wider column pushes the
        // others to the side, where the table scrolls to them, and takes none away.
        const count = Math.max(1, Math.floor((width - nameWidth - barSpace) / narrowest));
        return Array.from(columns).slice(0, count).join(",");
    }
    readonly property list<string> shown: shownNames === "" ? [] : shownNames.split(",")
    // Widths the user dragged, and those being dragged now.
    property var dragged: ({})
    // The width the user gave the names; 0: they take what the columns leave. In a narrow window they give way,
    // so that some columns stay in sight.
    readonly property real chosenName: dragged["name"] ?? Session.settings.columnWidths[name + "/name"] ?? 0
    readonly property real nameColumn: chosenName > 0 ? Math.min(chosenName, Math.max(nameWidth, width - barSpace - 2 * side - 3 * narrowest)) : 0
    readonly property real nameRoom: nameColumn > 0 ? nameColumn : nameWidth   // what the names need at least
    readonly property var widths: {
        const all = {};
        for (const column of available) {
            const width = dragged[column] ?? Session.settings.columnWidths[name + "/" + column];
            if (width !== undefined)
                all[column] = width;
        }
        return all;
    }
    readonly property real tableWidth: Math.max(width, nameRoom + barSpace + 2 * side
                                                       + Array.from(shown).reduce((sum, name) => sum + (widths[name] ?? column), 0))
    readonly property bool overflow: tableWidth > width + 1
    // One width for a heading and the values below it. In a wide window the columns spread out, so that a value is
    // not far from its name.
    readonly property real column: Math.max(narrowest, Math.min(narrowest * 1.7, (width - nameWidth * 2 - barSpace) / Math.max(1, shown.length)))
    // The table of a graphics device: its title says "graphics", so the headings do not have to.
    readonly property bool ofGraphics: name === "gpu"
    readonly property var definitions: ({
        cpu: {title: i18n("Processor"), sort: ProcessModel.ByCpu, help: Session.settings.cpuPerThread
              ? i18n("Share of the processor in use. 100% is one processor thread.") : i18n("Share of the whole processor in use.")},
        memory: {title: i18n("Memory"), sort: ProcessModel.ByMemory, help: i18n("Memory in RAM. Memory that programs share counts for each of them.")},
        memoryRead: {title: i18n("Read from RAM"), sort: ProcessModel.ByMemoryRead, help: i18n("Data it fetches from RAM each second.")},
        swap: {title: i18n("In swap"), sort: ProcessModel.BySwap, help: i18n("Its memory that was moved out to swap.")},
        readRate: {title: i18n("Read"), sort: ProcessModel.ByRead, help: i18n("Read from drives each second, all drives together.")},
        writeRate: {title: i18n("Write"), sort: ProcessModel.ByWrite, help: i18n("Written to drives each second, all drives together.")},
        readTotal: {title: i18n("Read in all"), sort: ProcessModel.ByReadTotal, help: i18n("Read from drives since it started.")},
        writeTotal: {title: i18n("Written in all"), sort: ProcessModel.ByWriteTotal, help: i18n("Written to drives since it started.")},
        gpu: {title: i18n("Graphics"), sort: ProcessModel.ByGpu, help: i18n("Share of the graphics processor in use.")},
        gpuReserved: {title: ofGraphics ? i18n("Reserved") : i18n("Reserved graphics"), sort: ProcessModel.ByGpuReserved,
                      help: i18n("Graphics memory in the part set aside for graphics only.")},
        gpuShared: {title: ofGraphics ? i18n("Shared") : i18n("Shared graphics"), sort: ProcessModel.ByGpuShared,
                    help: i18n("Graphics memory in ordinary RAM that graphics borrows.")},
        gpuMemory: {title: ofGraphics ? i18n("Total") : i18n("Graphics memory"), sort: ProcessModel.ByGpuMemory,
                    help: i18n("Reserved and shared graphics memory together.")},
        receive: {title: i18n("Download"), sort: ProcessModel.ByReceive, help: i18n("Received over the network each second (TCP).")},
        send: {title: i18n("Upload"), sort: ProcessModel.BySend, help: i18n("Sent over the network each second (TCP).")},
        connections: {title: i18n("Connections"), sort: ProcessModel.ByConnections, help: i18n("Connections to other computers (TCP).")},
        openFiles: {title: i18n("Files on drives"), sort: ProcessModel.ByOpenFiles, help: name === "disk"
                    ? i18n("Files it has open on this drive. Connections and devices are not counted.")
                    : i18n("Files it has open on your drives. Connections and devices are not counted.")},
        threads: {title: i18n("Threads"), sort: ProcessModel.ByThreads, help: i18n("Workers inside it.")},
        user: {title: i18n("User"), sort: ProcessModel.ByUser, text: true, help: i18n("Who it runs as.")},
        priority: {title: i18n("Priority"), sort: ProcessModel.ByPriority, help: i18n("From -20, first in line, to 19, last in line.")},
        state: {title: i18n("State"), sort: ProcessModel.ByState, text: true, help: i18n("What its main thread was doing at the last reading.")},
        pid: {title: i18n("ID"), sort: ProcessModel.ByPid, help: i18n("The number Linux gives a process.")}
    })

    // Shows or hides a column, and remembers the choice for this table.
    function toggleColumn(column: string): void {
        const now = Array.from(shown), next = now.includes(column) ? now.filter(other => other !== column) : now.concat(column);
        // "name" is always there: it also says that the user has chosen, when nothing else is left.
        Session.settings.setColumns(name, ["name"].concat(Array.from(available).filter(other => next.includes(other))));
    }
    // The menu with the columns: at the pointer, or below a button.
    function chooseColumns(button: Item): void { columnMenu.open(button); }

    DesktopMenu {
        id: columnMenu
        MenuEntry { text: i18n("As many as fit, as at the start"); enabled: root.keepAll || root.chosenName > 0 || Object.keys(root.widths).length > 0; onTriggered: Session.settings.resetColumns(root.name) }
        MenuEntry { separator: true }
    }
    Instantiator {
        model: root.available   // the same for as long as the table is there
        delegate: MenuEntry {
            required property string modelData
            checkable: true
            text: root.definitions[modelData].title
            checked: root.shown.includes(modelData)
            onTriggered: root.toggleColumn(modelData)
        }
        onObjectAdded: (index, object) => columnMenu.entries.push(object)
    }

    spacing: 0

    component SortHeader: ColumnHeader {
        required property int sorts
        active: root.processes.sortColumn === sorts
        descending: root.processes.descending
        onClicked: root.processes.sortBy(sorts)
    }

    // The line at the right of a heading: drag it to change the width of that column, double-click to give it back.
    component ColumnHandle: MouseArea {
        required property string column
        required property real current   // its width now
        objectName: "columnHandle"
        anchors.right: parent.right
        width: Kirigami.Units.smallSpacing * 2
        height: parent.height
        cursorShape: Qt.SplitHCursor
        preventStealing: true
        hoverEnabled: true
        property real from
        property real width0
        property real name0
        onPressed: mouse => {
            from = mapToItem(null, mouse.x, 0).x;
            width0 = current;
            name0 = nameHeading.width;
        }
        onPositionChanged: mouse => {
            if (!pressed)
                return;
            const names = column === "name";
            const wanted = width0 + mapToItem(null, mouse.x, 0).x - from;
            const most = Math.max(width0, Sizes.unit * (names ? 60 : 30));
            // The names keep their width, so that the line stays under the pointer.
            const next = {name: Math.round(name0)};
            next[column] = Math.round(Math.max(Sizes.unit * (names ? 6 : 3), Math.min(most, wanted)));
            root.dragged = next;
        }
        onReleased: {
            const width = root.dragged[column];
            if (width !== undefined) {
                // Kept with it, or the names would take the room again and the line would not be where it was left.
                if (column !== "name" && Session.settings.columnWidths[root.name + "/name"] === undefined)
                    Session.settings.setColumnWidth(root.name, "name", root.dragged["name"]);
                Session.settings.setColumnWidth(root.name, column, width);
            }
            root.dragged = ({});
        }
        onDoubleClicked: Session.settings.setColumnWidth(root.name, column, 0)
        Kirigami.Separator {
            anchors.horizontalCenter: parent.right
            height: parent.height * 0.6
            anchors.verticalCenter: parent.verticalCenter
            visible: parent.containsMouse || parent.pressed
        }
    }

    Item {
        id: headings
        objectName: "columnHeadings"
        Layout.fillWidth: true
        implicitHeight: headingRow.implicitHeight
        clip: true
        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: columnMenu.open()
        }
        Keys.onMenuPressed: columnMenu.open(headings)

        // Moves sideways with the rows.
        RowLayout {
            id: headingRow
            x: root.side - (list.contentX + list.leftMargin)
            width: root.tableWidth - 2 * root.side - root.barSpace
            spacing: 0
            SortHeader {
                id: nameHeading
                Layout.fillWidth: root.nameColumn === 0
                Layout.minimumWidth: root.nameColumn
                Layout.preferredWidth: root.nameColumn > 0 ? root.nameColumn : -1
                Layout.maximumWidth: root.nameColumn > 0 ? root.nameColumn : -1
                text: i18n("Name")
                help: i18n("The app or process. Click an app to see its processes.")
                sorts: ProcessModel.ByName
                alignLeft: true
                // Above the names: after the arrow of a group and the icon, where there are any.
                leftPadding: Kirigami.Units.largeSpacing + (root.processes.grouped ? Kirigami.Units.largeSpacing + Kirigami.Units.iconSizes.small : 0)
                             + (root.icons ? Kirigami.Units.largeSpacing + Kirigami.Units.iconSizes.smallMedium : 0)
                ColumnHandle { column: "name"; current: nameHeading.width }
            }
            Repeater {
                model: root.shown
                SortHeader {
                    id: heading
                    required property string modelData
                    readonly property var definition: root.definitions[modelData]
                    readonly property real chosenWidth: root.widths[modelData] ?? root.column
                    Layout.preferredWidth: chosenWidth
                    Layout.maximumWidth: chosenWidth
                    Layout.minimumWidth: chosenWidth
                    text: definition.title
                    help: definition.help
                    sorts: definition.sort
                    alignLeft: definition.text ?? false

                    ColumnHandle { column: heading.modelData; current: heading.chosenWidth }
                }
            }
            Item { visible: root.nameColumn > 0; Layout.fillWidth: true }   // what is left over
        }
    }

    ListView {
        id: list
        objectName: "processList"
        Layout.fillWidth: true
        Layout.fillHeight: root.scrolls
        Layout.preferredHeight: root.scrolls ? 0 : Math.max(contentHeight, root.rowHeight * root.leastRows) + bottomMargin
        model: root.processes
        clip: true
        interactive: root.scrolls || root.overflow
        contentWidth: root.tableWidth - root.side
        flickableDirection: !root.overflow ? Flickable.VerticalFlick : root.scrolls ? Flickable.HorizontalAndVerticalFlick : Flickable.HorizontalFlick
        bottomMargin: root.overflow && !root.scrolls ? Sizes.unit : 0
        Controls.ScrollBar.horizontal: Controls.ScrollBar { visible: root.overflow }
        Connections {
            target: root
            // Wide again: back to the left edge.
            function onOverflowChanged() { if (!root.overflow) list.contentX = -list.leftMargin; }
        }
        boundsBehavior: Flickable.StopAtBounds
        leftMargin: root.side
        reuseItems: true
        currentIndex: -1
        keyNavigationEnabled: true
        activeFocusOnTab: true
        Accessible.role: Accessible.Table
        Controls.ScrollBar.vertical: Controls.ScrollBar { visible: root.scrolls && list.contentHeight > list.height }
        HoverHandler { id: pointer }
        delegate: ProcessRow {
            width: root.tableWidth - 2 * root.side - root.barSpace
            columnWidth: root.column
            widths: root.widths
            nameColumn: root.nameColumn
            columns: root.shown
            textColumns: ["user", "state"]
            grouped: root.processes.grouped
            icons: root.icons
            lockedText: root.processes.lockedText
            chosen: root.chosen !== null && !isGroup && root.chosen.pid === pid && root.chosen.start === start
            onGroupToggled: root.processes.toggleGroup(app)
            onOpened: root.opened({pid: pid, start: start, name: name, iconName: iconName, mine: mine, user: user})
            onMenuWanted: button => menu.openFor(root.processes, index, name, members > 1, paused, nice, button)
        }
        PlainLabel {
            anchors.centerIn: parent
            width: parent.width - Sizes.unit * 4
            visible: root.empty
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: root.emptyText
        }
        Kirigami.LoadingPlaceholder {
            anchors.centerIn: parent
            visible: list.count === 0 && (Session.state === Session.Connecting || Session.state === Session.Live && !Session.processesKnown)
        }
    }

    // What all of them use together, for the columns that can be added up truthfully.
    Item {
        objectName: "columnTotals"
        Layout.fillWidth: true
        visible: Session.settings.columnTotals && list.count > 0
        implicitHeight: root.rowHeight
        clip: true
        Kirigami.Separator { width: parent.width; opacity: 0.6 }
        RowLayout {
            x: headingRow.x
            width: headingRow.width
            height: parent.height
            spacing: 0
            PlainLabel {
                Layout.fillWidth: root.nameColumn === 0
                Layout.minimumWidth: root.nameColumn
                Layout.preferredWidth: root.nameColumn > 0 ? root.nameColumn : -1
                Layout.maximumWidth: root.nameColumn > 0 ? root.nameColumn : -1
                leftPadding: Kirigami.Units.largeSpacing
                text: i18n("Total")
                font.weight: Font.DemiBold
            }
            Repeater {
                model: root.shown
                PlainLabel {
                    required property string modelData
                    readonly property var total: root.processes.totals[modelData] ?? null
                    readonly property real chosenWidth: root.widths[modelData] ?? root.column
                    Layout.preferredWidth: chosenWidth
                    Layout.minimumWidth: chosenWidth
                    Layout.maximumWidth: chosenWidth
                    rightPadding: Kirigami.Units.smallSpacing * 2
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    font.features: {"tnum": 1}
                    font.weight: Font.DemiBold
                    text: total?.text ?? ""
                    HoverHandler { id: over }
                    Controls.ToolTip.visible: over.hovered && total !== null
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    Controls.ToolTip.text: total?.help ?? ""
                }
            }
            Item { visible: root.nameColumn > 0; Layout.fillWidth: true }
        }
    }

    ProcessMenu { id: menu }
}
