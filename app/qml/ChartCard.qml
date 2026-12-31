// One graph with its title, the name of each line, and the value of now. The fields are explained in ChartsBlock.qml.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    id: root
    required property var def
    required property var page
    readonly property bool many: def.lines.length > 1

    inset: Kirigami.Units.largeSpacing * 1.75
    visible: !(def.optional && first.status === 3)

    ReadingRef {
        id: first
        device: root.def.lines[0].device ?? root.page.deviceId
        metric: root.def.lines[0].metric
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        RowLayout {
            Layout.fillWidth: true
            spacing: Sizes.unit
            CardTitle {
                Layout.alignment: Qt.AlignTop
                text: root.def.title
                subtitle: root.page.text(root.def.subtitle)
            }
            PlainLabel {
                Layout.alignment: Qt.AlignTop
                visible: !root.many
                text: first.value
                font.features: {"tnum": 1}
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.1
                font.weight: Font.DemiBold
            }
        }
        Flow {
            Layout.fillWidth: true
            visible: root.many
            spacing: Sizes.unit
            Repeater {
                model: root.many ? root.def.lines : []
                ColumnLayout {
                    id: entry
                    required property var modelData
                    spacing: Kirigami.Units.smallSpacing
                    ReadingRef {
                        id: reading
                        device: entry.modelData.device ?? root.page.deviceId
                        metric: entry.modelData.metric
                    }
                    BigValue {
                        // A place of a fixed width: the number beside it does not move when this one grows.
                        Layout.preferredWidth: Sizes.unit * 9
                        visible: root.def.values ?? false
                        text: reading.value
                    }
                    SmallLabel {
                        visible: text !== ""
                        text: root.page.text(entry.modelData.note)
                    }
                    RowLayout {
                        spacing: Kirigami.Units.smallSpacing * 1.5
                        Rectangle {
                            implicitWidth: 9
                            implicitHeight: 9
                            radius: 2
                            color: Tones.of(entry.modelData.tone)
                        }
                        SmallLabel { text: entry.modelData.label ?? reading.label }
                    }
                }
            }
        }
        // Beside a higher card the graph takes the room, so that both end on the same line.
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: Sizes.unit * (root.def.wide ? 11 : 8)
            Graph {
                id: graph
                anchors.fill: parent
                visible: !nothing.visible
                axis: true
                zoom: root.def.zoom ?? false
                device: root.page.deviceId
                lines: root.def.lines
                unit: root.def.unit
            }
            PlainLabel {
                id: nothing
                anchors.centerIn: parent
                visible: first.status > 1 && !graph.drawn
                text: first.status === 4 && root.def.unanswered !== undefined ? root.def.unanswered : i18n("No readings collected")
                color: Kirigami.Theme.disabledTextColor
            }
        }
        Loader {
            Layout.fillWidth: true
            active: root.def.more !== undefined
            visible: active
            sourceComponent: MoreReadings { def: root.def.more; device: root.page.deviceId }
        }
    }
}
