// The five apps that use the most of one thing. Always as high as five rows: nothing below it moves when one is gone.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    id: root
    property string title
    property string subtitle
    required property int sort
    required property list<string> values   // roles of the model, each in a column of its own
    property list<string> marks             // after each value, such as an arrow
    property string empty
    property int show: ProcessModel.Everything
    property string page                    // opened by the title
    readonly property int first: 5
    readonly property real rowHeight: Sizes.unit * 2.2

    inset: Kirigami.Units.largeSpacing * 1.75

    ProcessModel {
        id: apps
        show: root.show
        sortColumn: root.sort
        limit: root.first
        holdOrder: list.hovered
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        CardTitle { text: root.title; subtitle: root.subtitle }
        Kirigami.Separator { Layout.fillWidth: true; opacity: 0.6 }
        ListView {
            id: list
            readonly property alias hovered: pointer.hovered
            objectName: "topApps"
            Layout.fillWidth: true
            Layout.preferredHeight: root.rowHeight * root.first
            interactive: false
            clip: true
            model: apps
            HoverHandler { id: pointer }
            delegate: Controls.AbstractButton {
                id: row
                objectName: "topApp"
                required property var model
                required property string name
                required property string iconName
                width: ListView.view.width
                height: root.rowHeight
                leftPadding: Kirigami.Units.smallSpacing
                rightPadding: Kirigami.Units.smallSpacing
                hoverEnabled: true
                Accessible.name: [name].concat(root.values.map(role => row.model[role])).join(", ")
                onClicked: applicationWindow().open("processes", {search: name})
                background: Rectangle {
                    color: Qt.alpha(Kirigami.Theme.textColor, row.hovered || row.visualFocus ? 0.06 : 0)
                    radius: Kirigami.Units.cornerRadius
                }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    AppIcon { name: row.iconName }
                    PlainLabel { Layout.fillWidth: true; Layout.minimumWidth: 0; text: row.name; elide: Text.ElideRight; font.weight: Font.Medium }
                    Repeater {
                        model: root.values
                        PlainLabel {
                            required property int index
                            required property string modelData
                            objectName: "topAppValue"
                            // One line, and room for the longest amount: a new value moves nothing.
                            Layout.preferredWidth: widest.advanceWidth + Kirigami.Units.smallSpacing
                            Layout.minimumWidth: Layout.preferredWidth
                            horizontalAlignment: Text.AlignRight
                            wrapMode: Text.NoWrap
                            font.features: {"tnum": 1}
                            text: (row.model[modelData] ?? "") + (root.marks[index] ?? "")
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }
            PlainLabel {
                anchors.centerIn: parent
                visible: list.count === 0 && Session.state === Session.Live && Session.processesKnown
                text: root.empty
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }
    TextMetrics {
        id: widest
        font: Kirigami.Theme.defaultFont
        text: root.marks.length > 0 ? "8888.8 Mbit/s ↓" : "8888.8 MiB"
    }
}
