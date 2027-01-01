// One line of the process table: a process, or all processes of an app.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Controls.AbstractButton {
    id: root
    objectName: "processRow"

    required property var model  // every role, for the columns
    required property int index
    required property bool isGroup
    required property bool open
    required property int depth
    required property int members
    required property string app
    required property string name
    required property string iconName
    required property int pid
    required property string start
    required property string user
    required property bool paused
    required property bool mine
    required property int flags
    required property int nice

    property real columnWidth
    property var widths: ({})  // columns the user made wider or narrower
    property real nameColumn: 0   // the width the user gave the names; 0: what the columns leave
    property list<string> columns
    property list<string> textColumns  // written from the left, like their headings
    property bool chosen: false
    property bool grouped: true   // there are groups, so there is room for their arrow
    property bool icons: true
    property string lockedText
    signal groupToggled
    signal opened
    signal menuWanted(button: Item)   // null: at the pointer

    // How strongly a cell is tinted (0 to 100), and in which colour.
    readonly property var shares: ({cpu: ["cpuNumber", "cpu"], memory: ["memoryShare", "memory"]})

    hoverEnabled: true
    leftPadding: Kirigami.Units.largeSpacing
    rightPadding: 0
    implicitHeight: Sizes.unit * 2.1
    onClicked: isGroup ? groupToggled() : opened()
    Keys.onMenuPressed: menuWanted(root)
    Accessible.name: [name].concat(columns.map(column => cellText(column))).join(", ")

    // The text of one column. An app with several processes has no single ID.
    function cellText(column: string): string {
        return column === "pid" ? (members > 1 ? "" : String(pid)) : String(model[column]);
    }

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: root.menuWanted(null)
    }

    background: Item {
        Rectangle {
            anchors.fill: parent
            anchors.topMargin: 1
            anchors.bottomMargin: 1
            radius: Kirigami.Units.cornerRadius * 1.5
            color: Qt.alpha(Kirigami.Theme.textColor, root.chosen ? 0.13 : root.hovered ? 0.06 : 0)
            border.width: root.visualFocus ? 2 : 0
            border.color: Kirigami.Theme.focusColor
        }
    }

    contentItem: RowLayout {
        spacing: 0
        // The name and its marks.
        RowLayout {
            spacing: 0
            Layout.fillWidth: root.nameColumn === 0
            Layout.minimumWidth: root.nameColumn > 0 ? root.nameColumn - root.leftPadding : 0
            Layout.preferredWidth: root.nameColumn > 0 ? root.nameColumn - root.leftPadding : -1
            Layout.maximumWidth: root.nameColumn > 0 ? root.nameColumn - root.leftPadding : -1
            clip: true
            Kirigami.Icon {
                visible: root.grouped
                implicitWidth: Kirigami.Units.iconSizes.small
                implicitHeight: implicitWidth
                opacity: root.isGroup ? 0.6 : 0
                source: "arrow-right"
                rotation: root.open ? 90 : 0
                Behavior on rotation { NumberAnimation { duration: Kirigami.Units.shortDuration } }
            }
            AppIcon {
                visible: root.icons
                opacity: root.depth === 0 ? 1 : 0   // the processes of an app all have its icon: once is enough
                Layout.leftMargin: root.grouped ? Kirigami.Units.largeSpacing : 0
                Layout.rightMargin: Kirigami.Units.largeSpacing
                name: root.iconName
            }
            PlainLabel {
                Layout.leftMargin: root.depth * Kirigami.Units.largeSpacing
                // As wide as the name, but never so wide that it pushes the columns away.
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.maximumWidth: implicitWidth + 1
                text: root.paused ? i18nc("name of a paused process", "%1 (paused)", root.name) : root.name
                elide: Text.ElideRight
                font.weight: root.isGroup ? Font.Medium : Font.Normal
            }
            SmallLabel {
                Layout.leftMargin: Kirigami.Units.largeSpacing
                visible: root.isGroup && root.members > 1
                text: root.members
                Accessible.name: i18np("%1 process", "%1 processes", root.members)
            }
            Item { Layout.fillWidth: true }
            // Someone may be watching: this must be visible without opening the process.
            Kirigami.Icon {
                visible: (root.flags & 16) !== 0
                implicitWidth: Kirigami.Units.iconSizes.small
                implicitHeight: implicitWidth
                source: "camera-on"
                Accessible.name: i18n("Has a camera open")
            }
        }
        Repeater {
            model: root.columns
            // Nothing going on is written quietly, so that what is busy stands out.
            Item {
                id: cell
                required property string modelData
                readonly property var tint: root.shares[modelData] ?? null
                readonly property real share: tint === null ? 0 : root.model[tint[0]] ?? 0  // a row on its way out has no values
                readonly property real chosenWidth: root.widths[modelData] ?? root.columnWidth
                Layout.preferredWidth: chosenWidth
                Layout.minimumWidth: chosenWidth
                Layout.maximumWidth: chosenWidth
                Layout.fillHeight: true
                Rectangle {
                    anchors.fill: parent
                    anchors.topMargin: 2
                    anchors.bottomMargin: 2
                    anchors.leftMargin: 2
                    radius: Kirigami.Units.cornerRadius
                    visible: cell.share >= 1
                    color: Qt.alpha(Tones.of(cell.tint?.[1] ?? "cpu"), 0.05 + 0.45 * Math.sqrt(Math.min(100, cell.share) / 100))
                }
                readonly property string shownText: root.cellText(modelData)
                readonly property bool locked: shownText === root.lockedText
                // A whole table of the word "Locked" would hide the values between them.
                Kirigami.Icon {
                    visible: cell.locked
                    anchors.right: parent.right
                    anchors.rightMargin: Kirigami.Units.smallSpacing * 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.round(Kirigami.Units.iconSizes.small * 0.85)
                    height: width
                    source: visible ? Hardware.iconName("lock") : ""
                    isMask: true
                    color: Kirigami.Theme.disabledTextColor
                    opacity: 0.7
                }
                PlainLabel {
                    visible: !cell.locked
                    anchors.fill: parent
                    anchors.leftMargin: Kirigami.Units.smallSpacing * 2
                    anchors.rightMargin: Kirigami.Units.smallSpacing * 2
                    horizontalAlignment: root.textColumns.includes(cell.modelData) ? Text.AlignLeft : Text.AlignRight
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    font.features: {"tnum": 1}
                    text: cell.shownText
                    color: /^(0([.,]0+)?($|[^\d.,])|—|$)/.test(text) ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
                }
            }
        }
        Item { visible: root.nameColumn > 0; Layout.fillWidth: true }   // what is left over
    }
}
