// Everything that is plugged in or built in, by its kind. A click shows all that is known about a device.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Page {
    id: root
    title: i18n("Connected devices")
    subtitle: i18n("Displays, USB, Bluetooth and the parts inside the computer.")
    topics: ["connected", "bluetooth", "usb", "storage", "network", "media", "npu"]

    readonly property real rowHeight: Sizes.unit * 2.1
    readonly property real cellWidth: Math.max(Sizes.unit * 6, Math.min(Sizes.unit * 9, inner * 0.16))
    // Wide enough for the longest kind of device, such as "Bluetooth adapter".
    readonly property real typeWidth: Math.max(cellWidth, Sizes.unit * 7.5)
    readonly property int room: Math.floor((inner - Sizes.unit * 14 - typeWidth + cellWidth) / cellWidth)   // columns beside the name

    // In the order of their importance: in a narrow window the last ones are left out.
    readonly property var columns: [{title: i18n("Type")}, {title: i18n("Details")}, {title: i18n("Manufacturer"), metrics: ["device.maker", "disk.maker"]}, {title: i18n("Driver"), metrics: ["device.driver"]}]

    component Cells: Repeater {
        id: cells
        property var texts   // a function: the text of a column
        property bool heading: false
        model: root.columns
        PlainLabel {
            required property int index
            required property var modelData
            visible: index < root.room
            readonly property real wanted: index === 0 ? root.typeWidth : root.cellWidth
            Layout.preferredWidth: wanted
            Layout.minimumWidth: wanted
            Layout.maximumWidth: wanted
            rightPadding: Kirigami.Units.largeSpacing
            elide: Text.ElideRight
            text: cells.heading ? modelData.title : cells.texts(index, modelData)
            font: cells.heading ? Kirigami.Theme.smallFont : Kirigami.Theme.defaultFont
            color: cells.heading || text === "—" ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
        }
    }

    Panel {
        Layout.fillWidth: true
        inset: Kirigami.Units.largeSpacing * 1.75
        contentItem: ColumnLayout {
            spacing: 0
            GridLayout {
                Layout.fillWidth: true
                Layout.bottomMargin: Kirigami.Units.largeSpacing
                columns: root.inner < Sizes.unit * 34 ? 1 : 2
                columnSpacing: Kirigami.Units.largeSpacing
                rowSpacing: Kirigami.Units.largeSpacing
                PlainLabel { Layout.fillWidth: true; text: i18n("Select a device to see its connection, configuration and identification."); wrapMode: Text.Wrap }
                PageSearch {
                    id: filter
                    property string words
                    objectName: "tableFilter"
                    Layout.preferredWidth: Sizes.unit * 13
                    placeholderText: i18n("Name, type or driver")
                    results: filter
                    busy: applicationWindow().dialogOpen
                    shown: words
                    onEdited: text => words = text
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Sizes.unit * 1.5
                Layout.rightMargin: Kirigami.Units.smallSpacing
                Layout.preferredHeight: root.rowHeight
                spacing: 0
                SmallLabel { Layout.fillWidth: true; text: i18n("Device") }
                Cells { heading: true }
            }
            Repeater {
                id: groups
                model: Hardware.connected
                ColumnLayout {
                    id: group
                    required property var modelData
                    readonly property int count: devices.count
                    Layout.fillWidth: true
                    visible: count > 0
                    spacing: 0
                    DeviceListModel {
                        id: devices
                        kinds: [group.modelData.kind]
                        excludedTypes: ["ram"]
                        search: filter.words
                    }
                    Kirigami.Separator { Layout.fillWidth: true; opacity: 0.5 }
                    Fold {
                        title: group.modelData.title
                        side: String(devices.count)
                        open: true
                        ColumnLayout {
                            spacing: 0
                            Repeater {
                                model: devices
                                Controls.AbstractButton {
                                    id: row
                                    objectName: "deviceRow"
                                    required property string deviceId
                                    required property string name
                                    required property string kind
                                    required property string type
                                    required property string mainValue
                                    required property var cells
                                    readonly property bool chosen: applicationWindow().inspectedDevice === deviceId
                                    Layout.fillWidth: true
                                    implicitHeight: root.rowHeight
                                    leftPadding: Kirigami.Units.largeSpacing
                                    rightPadding: Kirigami.Units.smallSpacing
                                    hoverEnabled: true
                                    Accessible.name: name + ", " + about(0, root.columns[0])
                                    onClicked: applicationWindow().inspectDevice(deviceId)
                                    // The text of a column of this row; a dash when the device does not say it.
                                    function about(index: int, column: var): string {
                                        return (index === 0 ? Hardware.typeName(kind, type || Hardware.mediaType(kind, name)) : index === 1 ? group.modelData.detail ? cells[group.modelData.detail]?.text : mainValue
                                                : column.metrics.map(metric => cells[metric]?.text ?? "").find(text => text !== "")) || "—";
                                    }
                                    background: Rectangle {
                                        color: Qt.alpha(Kirigami.Theme.textColor, row.chosen ? 0.13 : row.hovered || row.visualFocus ? 0.06 : 0)
                                        radius: Kirigami.Units.cornerRadius
                                    }
                                    contentItem: RowLayout {
                                        spacing: 0
                                        TopicIcon {
                                            Layout.rightMargin: Kirigami.Units.largeSpacing
                                            size: Kirigami.Units.iconSizes.smallMedium
                                            topic: group.modelData.icon ?? "connected"
                                            type: row.type || Hardware.mediaType(row.kind, row.name)
                                        }
                                        PlainLabel { Layout.fillWidth: true; Layout.minimumWidth: 0; text: row.name; elide: Text.ElideRight; font.weight: Font.Medium }
                                        Cells { texts: (index, column) => row.about(index, column) }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Kirigami.LoadingPlaceholder {
        Layout.alignment: Qt.AlignHCenter
        visible: Session.state === Session.Connecting
    }
}
