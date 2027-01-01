// {type: "DevicesBlock", title, subtitle, kinds, nameTitle, columns: [...]}: devices, or parts of one, as a table.
//     columns   {metric, title}: a reading of the row's device. {role: "kind" | "type" | "mainValue", title}: something else about it.
//               `text`: written from the left. `meter`: a bar for a share of 100. `level`: the bar warns when it is nearly full.
//               `of`: the bar is the share of this reading of the page's device. In a narrow window the last ones are left out.
//     ofPage    only parts of the device the page is about        types     only these codes of "device.type"
//     sort, descending, filter (a field to search in)             folded    closed at the start
//     inspect   a click shows the details of the device           optional  not there without rows; else it says `empty`,
//     locked    said instead of `empty` while not unlocked        or "None"
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    id: root
    required property var def
    required property var page
    readonly property bool shown: !def.optional || rows.count > 0
    property bool all: false
    readonly property int first: 10
    readonly property real rowHeight: Sizes.unit * 2.1

    inset: Kirigami.Units.largeSpacing * (def.folded ? 1 : 1.75)

    DeviceListModel {
        id: rows
        kinds: root.def.kinds
        types: root.def.types ?? []
        parentDevice: root.def.ofPage ? root.page.deviceId : ""
        sortMetric: root.def.sort ?? ""
        descending: root.def.descending ?? false
    }
    ReadingRef { id: whole; device: root.page.deviceId; metric: root.def.columns.find(column => column.of !== undefined)?.of ?? "" }

    contentItem: Loader { sourceComponent: root.def.folded ? folded : plain }
    Component {
        id: folded
        Fold {
            title: root.def.title
            side: String(rows.count)
            content: table
        }
    }
    Component {
        id: plain
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            GridLayout {
                columns: root.availableWidth < Sizes.unit * 28 ? 1 : 2
                columnSpacing: Kirigami.Units.largeSpacing
                rowSpacing: Kirigami.Units.largeSpacing
                CardTitle { text: root.def.title; subtitle: root.page.text(root.def.subtitle) }
                PageSearch {
                    id: search
                    objectName: "tableFilter"
                    visible: root.def.filter ?? false
                    Layout.preferredWidth: Sizes.unit * 11
                    placeholderText: i18n("Filter")
                    busy: !visible || applicationWindow().dialogOpen
                    results: search
                    shown: rows.search
                    onEdited: words => rows.search = words
                }
            }
            Loader { Layout.fillWidth: true; sourceComponent: table }
        }
    }
    Component {
        id: table
        ColumnLayout {
            id: grid
            readonly property real cellWidth: Math.max(Sizes.unit * 6, Math.min(Sizes.unit * 10, width * 0.62 / root.def.columns.length))
            // As many columns as there is room for beside the name.
            readonly property int room: Math.max(1, Math.floor((width - Sizes.unit * 9) / cellWidth))
            spacing: 0

            component Cell: Item {
                required property int index
                visible: index < grid.room
                Layout.preferredWidth: grid.cellWidth
                Layout.minimumWidth: grid.cellWidth
                Layout.maximumWidth: grid.cellWidth
                Layout.fillHeight: true
            }
            RowLayout {
                visible: rows.count > 0
                Layout.fillWidth: true
                Layout.preferredHeight: root.rowHeight
                spacing: 0
                ColumnHeader {
                    Layout.fillWidth: true
                    alignLeft: true
                    help: root.def.nameHelp ?? i18n("The name of each one.")
                    text: root.def.nameTitle
                    active: rows.sortMetric === "name"
                    descending: rows.descending
                    onClicked: grid.sortBy("name", false)
                }
                Repeater {
                    model: root.def.columns
                    Cell {
                        id: heading
                        required property var modelData
                        readonly property string help: modelData.help ?? (modelData.metric === undefined ? "" : Session.help(modelData.metric))
                        // A column that does not sort has a disabled heading, which the pointer passes through.
                        HoverHandler { id: over; enabled: heading.modelData.metric === undefined }
                        Controls.ToolTip.visible: over.hovered && help !== ""
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        Controls.ToolTip.text: help
                        ColumnHeader {
                            help: heading.help
                            anchors.fill: parent
                            enabled: heading.modelData.metric !== undefined
                            alignLeft: heading.modelData.text || heading.modelData.meter ? true : false
                            text: heading.modelData.title
                            active: rows.sortMetric !== "" && rows.sortMetric === heading.modelData.metric && heading.modelData.of === undefined
                            descending: rows.descending
                            onClicked: grid.sortBy(heading.modelData.metric, !heading.modelData.text)
                        }
                    }
                }
            }
            // Sorts by this column. A second click turns the order around; `downFirst`: the largest first.
            function sortBy(metric: string, downFirst: bool): void {
                rows.descending = rows.sortMetric === metric ? !rows.descending : downFirst;
                rows.sortMetric = metric;
            }
            Kirigami.Separator { Layout.fillWidth: true; visible: rows.count > 0; opacity: 0.6 }
            ListView {
                objectName: "deviceTable"
                Layout.fillWidth: true
                // Only as many rows exist as are shown.
                Layout.preferredHeight: root.rowHeight * (root.all ? rows.count : Math.min(rows.count, root.first))
                interactive: false
                clip: true
                model: rows
                delegate: Controls.AbstractButton {
                    id: row
                    required property string deviceId
                    required property string name
                    required property string kind
                    required property string type
                    required property string mainValue
                    required property var cells
                    readonly property bool opens: root.def.inspect ?? false
                    width: ListView.view.width
                    height: root.rowHeight
                    leftPadding: Kirigami.Units.smallSpacing * 2
                    rightPadding: 0
                    hoverEnabled: opens
                    focusPolicy: opens ? Qt.StrongFocus : Qt.NoFocus
                    Accessible.name: [name].concat(root.def.columns.map(column => column.title + ": " + about(column))).join(", ")
                    onClicked: if (opens) applicationWindow().inspectDevice(deviceId)
                    // The text of a column of this row; a dash when the device does not say it.
                    function about(column: var): string {
                        return column.role === "kind" ? Hardware.kindNames[kind] ?? "—" : column.role === "type" ? Hardware.looks[type]?.name ?? "—"
                               : column.role === "mainValue" ? mainValue : cells[column.metric]?.text || "—";
                    }
                    background: Rectangle {
                        color: Qt.alpha(Kirigami.Theme.textColor, row.opens && (row.hovered || row.visualFocus) ? 0.06 : 0)
                        radius: Kirigami.Units.cornerRadius
                    }
                    contentItem: RowLayout {
                        spacing: 0
                        PlainLabel { Layout.fillWidth: true; Layout.minimumWidth: 0; text: row.name; elide: Text.ElideMiddle }
                        Repeater {
                            model: root.def.columns
                            Cell {
                                id: cell
                                required property var modelData
                                readonly property real number: row.cells[modelData.metric]?.number ?? 0
                                readonly property real share: modelData.of === undefined ? number : whole.number > 0 ? 100 * number / whole.number : 0
                                Meter {
                                    visible: cell.modelData.meter ?? false
                                    anchors.verticalCenter: parent.verticalCenter
                                    x: Kirigami.Units.smallSpacing * 2
                                    width: parent.width - 2 * x
                                    value: cell.share
                                    tone: cell.modelData.level ? Tones.level(root.page.topic, cell.share) : Tones.of(root.page.topic)
                                    Accessible.name: cell.modelData.title + ": " + Math.round(cell.share) + "%"
                                }
                                PlainLabel {
                                    visible: !cell.modelData.meter
                                    anchors.fill: parent
                                    anchors.leftMargin: Kirigami.Units.smallSpacing * 2
                                    anchors.rightMargin: Kirigami.Units.smallSpacing * 2
                                    horizontalAlignment: cell.modelData.text ? Text.AlignLeft : Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                    font.features: {"tnum": 1}
                                    text: row.about(cell.modelData)
                                    color: text === "—" ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
                                    // A cut text is read under the pointer; as text only, whoever chose it.
                                    HoverHandler { id: over }
                                    Controls.ToolTip.visible: over.hovered && truncated
                                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    Controls.ToolTip.text: Session.formatter.plain(text)
                                }
                            }
                        }
                    }
                }
            }
            PlainLabel {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                visible: rows.count === 0 && Session.state === Session.Live
                text: rows.search.trim() !== "" ? i18n("Nothing matches")
                      : !Session.admin.unlocked && root.def.locked !== undefined ? root.def.locked : root.def.empty ?? i18n("None")
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
            }
            Controls.Button {
                Layout.alignment: Qt.AlignHCenter
                visible: rows.count > root.first
                flat: true
                text: root.all ? i18n("Show fewer") : i18n("Show all %1", rows.count)
                onClicked: root.all = !root.all
            }
        }
    }
}
