// All details of the chosen process, beside the list.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

InspectorFrame {
    id: root

    readonly property alias process: inspector.process
    // Variables given at the start often hold passwords: shown only after a click, and hidden again for the next process.
    property bool showSettings: false
    // What is shown: "" for the details, or the name of a list.
    property string list: ""
    // Groups of the details the user opened or closed, by their title. Kept for the next process.
    property var folded: ({})

    // The first group is open, the longer ones below it are not.
    function isClosed(group: string): bool { return folded[group] ?? group !== i18n("At a glance"); }
    // Opens or closes a group, and remembers it. A new object, so that the bindings notice.
    function toggle(group: string): void { folded = Object.assign({}, folded, {[group]: !isClosed(group)}); }

    // Shows a process, with its variables hidden again. Called by InspectorFrame.
    function show(process: var): void {
        inspector.process = process;
        showSettings = false;
    }

    title: process.name ?? ""
    subtitle: i18n("Process %1 · %2", String(process.pid ?? ""), process.user ?? "")
    appIcon: process.iconName ?? ""

    ProcessInspector {
        id: inspector
        active: root.visible   // nothing is read about a process nobody looks at
        list: root.list
    }

    component Tab: Pill {
        property string name
        objectName: "panelTab"
        checked: root.list === name
        onClicked: root.list = name
        leftPadding: Kirigami.Units.largeSpacing
        topPadding: Kirigami.Units.smallSpacing
        font: Kirigami.Theme.smallFont
    }

    Kirigami.InlineMessage {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.smallSpacing
        visible: inspector.ended
        type: Kirigami.MessageType.Information
        text: i18n("This process has ended. These are its last values.")
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: Kirigami.Units.largeSpacing * 1.5
        Layout.rightMargin: Kirigami.Units.largeSpacing * 1.5
        Layout.bottomMargin: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing
        // The other lists say it themselves: without the administrator they are empty.
        visible: root.list === "" && inspector.needsAdmin && !Session.admin.unlocked && !inspector.ended
        SmallLabel {
            Layout.fillWidth: true
            text: i18n("Only the administrator may see some details of this process.")
            wrapMode: Text.Wrap
        }
        Controls.Button {
            text: i18n("Unlock")
            icon.name: Hardware.iconName("unlock")
            enabled: !Session.admin.asking
            onClicked: Session.admin.unlock()
        }
    }
    Flow {
        Layout.fillWidth: true
        Layout.leftMargin: Kirigami.Units.largeSpacing * 1.5
        Layout.rightMargin: Kirigami.Units.largeSpacing
        Layout.bottomMargin: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.smallSpacing
        Tab { text: i18n("Details"); name: "" }
        Tab { text: i18nc("files, connections and devices a process has open", "All open"); name: "files" }
        Tab { text: i18nc("the network connections of a process", "Network"); name: "connections" }
        Tab { text: i18n("Threads"); name: "threads" }
        Tab { text: i18n("Limits"); name: "limits" }
        Tab { text: i18nc("environment variables of a process", "Variables"); name: "environment" }
    }

    StackLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        currentIndex: root.list === "" ? 0 : 1

        Controls.ScrollView {
            ListView {
                model: inspector
                clip: true
                section.property: "section"
                section.delegate: Controls.AbstractButton {
                    id: heading
                    objectName: "groupHeading"
                    required property string section
                    readonly property bool closed: root.isClosed(section)
                    width: ListView.view.width
                    leftPadding: Kirigami.Units.largeSpacing
                    topPadding: Sizes.unit * 0.7
                    bottomPadding: Kirigami.Units.smallSpacing
                    hoverEnabled: true
                    activeFocusOnTab: true
                    Accessible.name: section
                    Accessible.description: closed ? i18n("Folded away. Click to show.") : i18n("Click to fold away.")
                    onClicked: root.toggle(section)
                    background: Rectangle {
                        visible: heading.hovered || heading.visualFocus
                        color: Qt.alpha(Kirigami.Theme.textColor, 0.06)
                        radius: Kirigami.Units.cornerRadius
                    }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon {
                            implicitWidth: Kirigami.Units.iconSizes.small
                            implicitHeight: implicitWidth
                            source: "arrow-right"
                            rotation: heading.closed ? 0 : 90
                        }
                        SmallLabel {
                            Layout.fillWidth: true
                            text: heading.section
                            font.weight: Font.DemiBold
                        }
                    }
                }
                delegate: ReadingRow {
                    required property string metric
                    width: ListView.view.width
                    quiet: true
                    part: metric === "process.gpu.reserved" || metric === "process.gpu.shared"
                    readonly property bool closed: root.isClosed(ListView.section)
                    visible: !closed
                    height: closed ? 0 : implicitHeight
                }
            }
        }
        Controls.ScrollView {
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
            ListView {
                id: table
                readonly property bool secret: inspector.list === "environment" && !root.showSettings
                // Which column of a list is its name, which one stands at the end of that line, and which below.
                readonly property var shape: ({
                    files: {name: 1, end: 0, below: []},
                    connections: {name: 2, other: 1, end: 3, below: [0, 1]},  // who waits for a connection has no other end
                    threads: {name: 1, end: 2, below: [0, 3, 5]},
                    limits: {name: 0, end: 1, below: [2]},
                    environment: {name: 0, end: -1, below: [1]}
                })[inspector.list] ?? ({name: 0, end: -1, below: []})
                model: secret ? null : inspector.table
                clip: true
                delegate: Controls.Control {
                    id: line
                    required property var cells
                    readonly property var shape: table.shape
                    width: ListView.view.width
                    leftPadding: Kirigami.Units.largeSpacing * 1.5
                    rightPadding: leftPadding
                    topPadding: Kirigami.Units.smallSpacing * 1.5
                    bottomPadding: topPadding
                    contentItem: ColumnLayout {
                        spacing: 0
                        RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            PlainLabel {
                                readonly property string name: line.cells[line.shape.name] ?? ""
                                Layout.fillWidth: true
                                text: line.shape.other !== undefined && name.endsWith(":*") ? line.cells[line.shape.other] : name
                                wrapMode: Text.WrapAnywhere
                            }
                            PlainLabel {
                                Layout.alignment: Qt.AlignTop
                                visible: line.shape.end >= 0
                                text: line.cells[line.shape.end] ?? ""
                                color: Kirigami.Theme.disabledTextColor
                                font.features: {"tnum": 1}
                            }
                        }
                        SmallLabel {
                            Layout.fillWidth: true
                            visible: line.shape.below.length > 0
                            // A variable is its name and its value; everything else needs a heading.
                            text: line.shape.end < 0 ? line.cells[1] ?? ""
                                  : line.shape.below.map(column => i18nc("name of a reading: its value", "%1: %2", inspector.columns[column] ?? "", line.cells[column] ?? "")).join("  ·  ")
                            wrapMode: line.shape.end < 0 ? Text.WrapAnywhere : Text.Wrap
                        }
                    }
                }
                footer: PlainLabel {
                    width: ListView.view.width
                    height: inspector.cut ? implicitHeight : 0
                    visible: inspector.cut
                    padding: Kirigami.Units.largeSpacing
                    text: i18n("There are more. Only the first %1 are shown.", table.count)
                }
                Kirigami.PlaceholderMessage {
                    readonly property bool locked: inspector.needsAdmin && !Session.admin.unlocked
                    anchors.centerIn: parent
                    width: parent.width - Sizes.unit * 2
                    visible: table.count === 0 && !inspector.ended && !inspector.waiting
                    type: Kirigami.PlaceholderMessage.Informational
                    icon.name: locked || table.secret ? Hardware.iconName("lock") : ""
                    icon.color: Kirigami.Theme.disabledTextColor
                    text: locked ? i18n("Only the administrator may see this")
                          : inspector.needsAdmin ? i18n("Linux does not show this")
                          : table.secret ? i18n("Variables can contain passwords") : i18n("None right now")
                    helpfulAction: Kirigami.Action {
                        enabled: locked ? !Session.admin.asking : table.secret && !inspector.needsAdmin
                        text: locked ? i18n("Unlock") : i18n("Show")
                        readonly property bool locked: inspector.needsAdmin && !Session.admin.unlocked
                        icon.name: locked ? Hardware.iconName("unlock") : "password-show-on"
                        onTriggered: locked ? Session.admin.unlock() : root.showSettings = true
                    }
                }
            }
        }
    }
}
