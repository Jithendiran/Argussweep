// {type: "ShareBlock", title, subtitle, total, parts: [{metric, tone, page, tab}]}: one bar that is all of `total`, and the size of
// each part. The parts add up to the whole. `page`: opened by a click on the part.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    id: root
    required property var def
    required property var page
    // Only the name of a colour is in the list: items must not be made anew while the desktop's theme changes.
    function colorOf(tone: string): color { return tone !== "" ? Tones.of(tone) : Qt.alpha(Kirigami.Theme.textColor, 0.13); }

    inset: Kirigami.Units.largeSpacing * 1.75
    ReadingRef { id: whole; device: root.page.deviceId; metric: root.def.total }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.largeSpacing * 1.5
        CardTitle { text: root.def.title; subtitle: root.page.text(root.def.subtitle) }
        Row {
            id: bar
            Layout.fillWidth: true
            Layout.preferredHeight: Sizes.unit * 0.9
            spacing: 2
            Repeater {
                model: root.def.parts
                Rectangle {
                    required property int index
                    required property var modelData
                    height: bar.height
                    width: whole.number > 0 ? Math.max(0, (bar.width - bar.spacing * (root.def.parts.length - 1)) * Math.min(1, part.number / whole.number)) : 0
                    color: root.colorOf(modelData.tone)
                    topLeftRadius: index === 0 ? Kirigami.Units.cornerRadius : 0
                    bottomLeftRadius: topLeftRadius
                    topRightRadius: index === root.def.parts.length - 1 ? Kirigami.Units.cornerRadius : 0
                    bottomRightRadius: topRightRadius
                    ReadingRef { id: part; device: root.page.deviceId; metric: modelData.metric }
                }
            }
        }
        GridLayout {
            Layout.fillWidth: true
            readonly property int most: Math.max(1, Math.floor(root.availableWidth / (Sizes.unit * 8)))
            columns: Math.min(most, root.def.parts.length)
            columnSpacing: Sizes.unit
            rowSpacing: Kirigami.Units.largeSpacing
            uniformCellWidths: true
            Repeater {
                model: root.def.parts
                Controls.AbstractButton {
                    id: entry
                    required property var modelData
                    readonly property bool leads: modelData.page !== undefined
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    hoverEnabled: true
                    focusPolicy: leads ? Qt.StrongFocus : Qt.NoFocus
                    Accessible.name: reading.label + ": " + reading.value
                    onClicked: if (leads) applicationWindow().open(modelData.page, {tab: modelData.tab ?? 0})
                    background: null
                    ReadingRef { id: reading; device: root.page.deviceId; metric: entry.modelData.metric }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Rectangle {
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: Kirigami.Units.smallSpacing
                            implicitWidth: 10
                            implicitHeight: 10
                            radius: 3
                            color: root.colorOf(entry.modelData.tone)
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            SmallLabel {
                                Layout.fillWidth: true
                                text: reading.label
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                font.underline: entry.leads && (entry.hovered || entry.visualFocus)
                            }
                            PlainLabel {
                                text: reading.value
                                font.weight: Font.DemiBold
                                font.features: {"tnum": 1}
                            }
                        }
                    }
                }
            }
        }
    }
}
