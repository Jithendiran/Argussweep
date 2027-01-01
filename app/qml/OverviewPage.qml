// The start page: the state of the whole computer, and the apps behind it.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Page {
    id: root
    title: i18n("Overview")
    subtitle: i18n("Current resource use and the apps behind it.")
    topics: ["cpu", "memory", "gpu", "network", "storage", "processes"]

    readonly property bool graphics: gpu.deviceId !== ""
    DeviceRef { id: gpu; device: "first:gpu" }
    DeviceRef { id: net; device: "first:net,net-virtual" }
    DeviceRef { id: volume; device: "named:volume:/" }
    // The values that are known, one after the other.
    function facts(device: string, metrics: list<string>): string {
        return Session.revision < 0 ? "" : metrics.map(metric => Session.text(device, metric)).filter(value => value !== "").join(" · ");
    }

    GridLayout {
        Layout.fillWidth: true
        readonly property int tiles: root.graphics ? 4 : 3
        readonly property int most: root.columnsFor(Sizes.unit * 9)
        columns: most >= tiles && root.inner >= tiles * Sizes.unit * 11 ? tiles : Math.min(2, most)
        columnSpacing: root.gap
        rowSpacing: root.gap
        uniformCellWidths: true

        component Summary: Tile {
            id: summary
            property alias metric: reading.metric
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            value: reading.value
            help: reading.help
            ReadingRef { id: reading; device: summary.device }
        }
        Summary {
            text: i18n("Processor"); tone: "cpu"; page: "cpu"; device: "cpu"; metric: "cpu.usage"; unit: "percent"
            note: root.facts("cpu", ["cpu.temperature", "cpu.frequency", "cpu.power"])
            lines: [{metric: "cpu.usage", tone: "cpu"}]
        }
        Summary {
            text: i18n("Memory"); tone: "memory"; page: "memory"; device: "memory"; metric: "memory.used"; unit: "percent"
            note: Hardware.withValue(root.facts("memory", ["memory.total"]), size => i18n("of %1 usable", size))
            lines: [{metric: "memory.usage", tone: "memory"}]
        }
        Summary {
            visible: root.graphics
            text: i18n("Graphics"); tone: "gpu"; page: "gpu"; device: gpu.deviceId; metric: "gpu.usage"; unit: "percent"
            // Both parts of the graphics memory by name: one number would leave out most of it on built-in graphics.
            note: [root.facts(gpu.deviceId, ["gpu.temperature"]),
                   [Hardware.withValue(root.facts(gpu.deviceId, ["gpu.vram.used"]), size => i18n("Reserved %1", size)),
                    Hardware.withValue(root.facts(gpu.deviceId, ["gpu.shared.used"]), size => i18n("Shared %1", size))].filter(part => part !== "").join(" · ")
                  ].filter(part => part !== "").join("\n")
            lines: [{metric: "gpu.usage", tone: "gpu"}]
        }
        Tile {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            text: net.name === "" ? i18n("Network") : i18nc("%1 is the kind of adapter", "Network · %1", Hardware.looks[net.type]?.name ?? net.name)
            tone: "network"
            page: "network"
            device: net.deviceId
            unit: "net-bytes/s"
            value: down.value + ", " + up.value
            lines: [{metric: "net.receive.rate", tone: "network"}, {metric: "net.send.rate", tone: "storage"}]
            ReadingRef { id: down; device: net.deviceId; metric: "net.receive.rate" }
            ReadingRef { id: up; device: net.deviceId; metric: "net.send.rate" }
            body: Component {
                GridLayout {
                    id: rates
                    // By the longest text there can be, so that the tile keeps its shape while the numbers change.
                    readonly property bool narrow: width < 2 * longest.advanceWidth + columnSpacing
                    TextMetrics { id: longest; text: "888.8 Mbit/s"; font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.25; font.weight: Font.DemiBold }
                    columns: narrow ? 1 : 2
                    columnSpacing: Kirigami.Units.largeSpacing
                    rowSpacing: Kirigami.Units.smallSpacing
                    component Rate: GridLayout {
                        property alias name: name.text
                        property alias rate: rate.text
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        columns: rates.narrow ? 2 : 1
                        rowSpacing: 0
                        SmallLabel { id: name }
                        PlainLabel {
                            id: rate
                            objectName: "rate"
                            Layout.fillWidth: true
                            horizontalAlignment: rates.narrow ? Text.AlignRight : Text.AlignLeft
                            elide: Text.ElideRight
                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * (rates.narrow ? 1 : 1.25)
                            font.weight: Font.DemiBold
                            font.features: {"tnum": 1}
                        }
                    }
                    Rate { name: i18n("Download"); rate: down.value }
                    Rate { name: i18n("Upload"); rate: up.value }
                }
            }
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: Math.min(2, root.columnsFor(Sizes.unit * 18))
        columnSpacing: root.gap
        rowSpacing: root.gap
        uniformCellWidths: true

        // A line that leads to a page: a name, a few words, and a value at the end.
        component Strip: Controls.AbstractButton {
            id: strip
            property string page
            property string note
            property string value
            property real level: -1
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            hoverEnabled: true
            leftPadding: Kirigami.Units.largeSpacing * 1.75
            rightPadding: leftPadding
            topPadding: Kirigami.Units.largeSpacing * 1.5
            bottomPadding: topPadding
            Accessible.name: text + ": " + value + ", " + note
            onClicked: applicationWindow().open(page)
            background: PanelBackground { raised: strip.hovered; focused: strip.visualFocus }
            contentItem: RowLayout {
                spacing: Sizes.unit
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    CardTitle { text: strip.text; subtitle: strip.note }
                    Meter {
                        Layout.fillWidth: true
                        visible: strip.level >= 0
                        value: strip.level
                        tone: Tones.level("storage", strip.level)
                    }
                }
                PlainLabel { text: strip.value; font.features: {"tnum": 1} }
            }
        }
        Strip {
            text: i18n("System drive")
            page: "storage"
            visible: volume.deviceId !== ""
            value: Hardware.withValue(root.facts(volume.deviceId, ["volume.usage"]), share => i18n("%1 used", share))
            note: Hardware.withValue(root.facts(volume.deviceId, ["volume.free"]), size => i18n("%1 free", size))
            level: usage.known ? usage.number : -1
            ReadingRef { id: usage; device: volume.deviceId; metric: "volume.usage" }
        }
        Strip {
            text: i18n("System load")
            page: "cpu"
            value: root.facts("cpu", ["system.load"]) || "—"
            note: i18n("Average runnable and waiting tasks of the last 1, 5 and 15 minutes")
        }
    }

    PlainLabel {
        Layout.topMargin: Kirigami.Units.smallSpacing
        text: i18n("Top applications")
        font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.2
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
    }
    GridLayout {
        Layout.fillWidth: true
        columns: Math.min(2, root.columnsFor(Sizes.unit * 18))
        columnSpacing: root.gap
        rowSpacing: root.gap
        uniformCellWidths: true

        component Top: TopApps { Layout.fillWidth: true; Layout.preferredWidth: 1 }
        Top { title: i18n("Processor"); subtitle: i18n("Processor usage"); sort: ProcessModel.ByCpu; values: ["cpu"] }
        Top { title: i18n("Memory"); subtitle: i18n("Memory in RAM"); sort: ProcessModel.ByMemory; values: ["memory"] }
        Top {
            visible: root.graphics
            title: i18n("Graphics"); subtitle: i18n("Graphics usage"); sort: ProcessModel.ByGpu; values: ["gpu"]
            show: ProcessModel.UsesGraphics; empty: i18n("No program uses the graphics processor")
        }
        Top {
            title: i18n("Network"); subtitle: i18n("TCP download and upload"); sort: ProcessModel.ByReceive; values: ["receive", "send"]; marks: [" ↓", " ↑"]
            show: ProcessModel.UsesNetwork; empty: i18n("No program uses the network")
        }
    }
}
