// {type: "ThreadsBlock", title, kinds, metric, tone}: many small parts of one device that measure the same, each with its own graph.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    id: root
    required property var def
    required property var page
    readonly property int graphsUpTo: 64   // more than that would be work of its own to draw

    inset: Kirigami.Units.largeSpacing
    readonly property bool shown: parts.count > 0
    DeviceListModel { id: parts; kinds: root.def.kinds; parentDevice: root.page.deviceId }

    contentItem: Fold {
        title: root.def.title
        side: i18np("%1 thread", "%1 threads", parts.count)
        GridLayout {
            columns: Math.max(1, Math.floor(root.availableWidth / (Sizes.unit * 9)))
            columnSpacing: root.page.gap
            rowSpacing: root.page.gap
            uniformCellWidths: true
            Repeater {
                model: parts
                ColumnLayout {
                    id: part
                    required property string deviceId
                    required property string name
                    required property string mainValue
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.margins: Kirigami.Units.smallSpacing
                    spacing: Kirigami.Units.smallSpacing
                    RowLayout {
                        SmallLabel { Layout.fillWidth: true; text: part.name }
                        PlainLabel { text: part.mainValue; font.weight: Font.DemiBold; font.features: {"tnum": 1} }
                    }
                    Graph {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Sizes.unit * 2.2
                        visible: parts.count <= root.graphsUpTo
                        interactive: false
                        lineWidth: 1.5
                        device: part.deviceId
                        lines: [{metric: root.def.metric, tone: root.def.tone}]
                        unit: "percent"
                    }
                }
            }
        }
    }
}
