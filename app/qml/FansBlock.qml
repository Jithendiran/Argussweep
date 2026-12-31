// {type: "FansBlock"}: the speed of every fan the motherboard measures, and one graph for all of them.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

ColumnLayout {
    id: root
    required property var def
    required property var page
    readonly property var tones: ["cpu", "storage", "network", "gpu", "memory"]
    // Made again only when a fan is added or gone, never for a new speed.
    property var lines: []
    // One line of the graph for each fan, as many as there are colours.
    function collect(): void {
        const found = [];
        for (let i = 0; i < Math.min(fans.count, tones.length); ++i)
            found.push({device: fans.idAt(i), metric: "sensor.fan", tone: tones[i], label: ""});
        lines = found;
    }
    readonly property bool shown: fans.count > 0
    spacing: page.gap
    DeviceListModel {
        id: fans
        kinds: ["sensor"]
        mainMetric: "sensor.fan"
        onCountChanged: root.collect()
        Component.onCompleted: root.collect()
    }
    GridLayout {
        Layout.fillWidth: true
        columns: root.page.columnsFor(Sizes.unit * 11)
        columnSpacing: root.page.gap
        rowSpacing: root.page.gap
        uniformCellWidths: true
        Repeater {
            model: fans
            Tile {
                required property int index
                required property string name
                required property string mainValue
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                text: name
                value: mainValue
                tone: root.tones[index] ?? ""
            }
        }
    }
    Panel {
        Layout.fillWidth: true
        contentItem: ColumnLayout {
            CardTitle { text: i18n("Fan speed"); subtitle: i18n("Turns per minute") }
            Graph {
                Layout.fillWidth: true
                Layout.preferredHeight: Sizes.unit * 11
                axis: true
                lines: root.lines
                unit: "rpm"
            }
        }
    }
}
