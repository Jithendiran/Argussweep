// The processes, or those that use one part of the computer, as a table with sortable headings. The user can add and take
// away columns and drag their widths; both are remembered for each table by its `name`.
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
    readonly property real nameWidth: Sizes.unit * 11
    readonly property real side: Kirigami.Units.largeSpacing
    readonly property real barSpace: Sizes.unit
    readonly property list<string> shown: {
        if (keepAll)
            return Array.from(available).filter(name => chosenColumns.includes(name));
        let room = width - nameWidth - barSpace, count = 0;
        for (const name of columns) {
            room -= widths[name] ?? narrowest;
            if (room < 0 && count > 0)
                break;
            ++count;
        }
        return Array.from(columns).slice(0, count);
    }
    // Widths the user dragged, and the one being dragged now.
    property var dragged: ({})
    readonly property var widths: {
        const all = {};
        for (const column of available) {
            const width = dragged[column] ?? Session.settings.columnWidths[name + "/" + column];
            if (width !== undefined)
                all[column] = width;
        }
        return all;
    }
    readonly property real tableWidth: Math.max(width, nameWidth + barSpace + 2 * side
                                                       + Array.from(shown).reduce((sum, name) => sum + (widths[name] ?? column), 0))
    readonly property bool overflow: tableWidth > width + 1
    // One width for a heading and the values below it. In a wide window the columns spread out, so that a value is
    // not far from its name.
    readonly property real column: Math.max(narrowest, Math.min(narrowest * 1.7, (width - nameWidth * 2 - barSpace) / Math.max(1, shown.length)))
    readonly property var definitions: ({
        cpu: {title: i18n("Processor"), sort: ProcessModel.ByCpu},
        memory: {title: i18n("Memory"), sort: ProcessModel.ByMemory},
        memoryRead: {title: i18n("Read from RAM"), sort: ProcessModel.ByMemoryRead},
        swap: {title: i18n("In swap"), sort: ProcessModel.BySwap},
        readRate: {title: i18n("Read"), sort: ProcessModel.ByRead},
        writeRate: {title: i18n("Write"), sort: ProcessModel.ByWrite},
        readTotal: {title: i18n("Read in all"), sort: ProcessModel.ByReadTotal},
        writeTotal: {title: i18n("Written in all"), sort: ProcessModel.ByWriteTotal},
        gpu: {title: i18n("Graphics"), sort: ProcessModel.ByGpu},
        gpuMemory: {title: i18n("Graphics memory"), sort: ProcessModel.ByGpuMemory},
        receive: {title: i18n("Download"), sort: ProcessModel.ByReceive},
        send: {title: i18n("Upload"), sort: ProcessModel.BySend},
        connections: {title: i18n("Connections"), sort: ProcessModel.ByConnections},
        openFiles: {title: i18n("Open files"), sort: ProcessModel.ByOpenFiles},
        threads: {title: i18n("Threads"), sort: ProcessModel.ByThreads},
        user: {title: i18n("User"), sort: ProcessModel.ByUser, text: true},
        priority: {title: i18n("Priority"), sort: ProcessModel.ByPriority},
        state: {title: i18n("State"), sort: ProcessModel.ByState, text: true},
        pid: {title: i18n("ID"), sort: ProcessModel.ByPid}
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
        MenuEntry { text: i18n("As many as fit, as at the start"); enabled: root.keepAll; onTriggered: Session.settings.resetColumns(root.name) }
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
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: i18n("Name")
                sorts: ProcessModel.ByName
                alignLeft: true
                // Above the names: after the arrow of a group and the icon, where there are any.
                leftPadding: Kirigami.Units.largeSpacing + (root.processes.grouped ? Kirigami.Units.largeSpacing + Kirigami.Units.iconSizes.small : 0)
                             + (root.icons ? Kirigami.Units.largeSpacing + Kirigami.Units.iconSizes.smallMedium : 0)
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
                    sorts: definition.sort
                    alignLeft: definition.text ?? false

                    // The line between two headings: drag it to change the width of the column on its right.
                    MouseArea {
                        objectName: "columnHandle"
                        width: Kirigami.Units.smallSpacing * 2
                        height: parent.height
                        cursorShape: Qt.SplitHCursor
                        preventStealing: true
                        hoverEnabled: true
                        property real from
                        property real width0
                        onPressed: mouse => {
                            from = mapToItem(null, mouse.x, 0).x;
                            width0 = heading.chosenWidth;
                        }
                        onPositionChanged: mouse => {
                            if (!pressed)
                                return;
                            const wanted = width0 + from - mapToItem(null, mouse.x, 0).x;
                            root.dragged = {[heading.modelData]: Math.round(Math.max(Sizes.unit * 3, Math.min(Sizes.unit * 30, wanted)))};
                        }
                        onReleased: {
                            const width = root.dragged[heading.modelData];
                            if (width !== undefined)
                                Session.settings.setColumnWidth(root.name, heading.modelData, width);
                            root.dragged = ({});
                        }
                        onDoubleClicked: Session.settings.setColumnWidth(root.name, heading.modelData, 0)
                        Kirigami.Separator {
                            anchors.horizontalCenter: parent.left
                            height: parent.height * 0.6
                            anchors.verticalCenter: parent.verticalCenter
                            visible: parent.containsMouse || parent.pressed
                        }
                    }
                }
            }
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
            columns: root.shown
            textColumns: ["user", "state"]
            grouped: root.processes.grouped
            icons: root.icons
            lockedText: root.processes.lockedText
            chosen: root.chosen !== null && !isGroup && root.chosen.pid === pid && root.chosen.start === start
            onGroupToggled: root.processes.toggleGroup(app)
            onOpened: root.opened({pid: pid, start: start, name: name, iconName: iconName, mine: mine, user: user})
            onMenuWanted: button => menu.openFor(root.processes, index, name, isGroup, paused, nice, button)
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
                Layout.fillWidth: true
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
        }
    }

    ProcessMenu { id: menu }
}
