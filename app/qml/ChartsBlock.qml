// {type: "ChartsBlock", charts: [{title, subtitle, unit, lines, zoom, wide, values, optional, more}]}
// `lines`: see Graph.qml, with `label` instead of the name of the reading, and `note` under the number of now (`values`). `wide`: over the whole page. `values`: the numbers of
// now in large. `optional`: not there when this device does not measure it. `unanswered`: what to say instead when whoever reads the value did not answer. `more`: readings to unfold, see ReadingsCard.qml.
import QtQuick
import QtQuick.Layouts
import io.github.jithendiran.Argussweep

GridLayout {
    id: root
    required property var def
    required property var page
    columns: Math.min(2, page.columnsFor(Sizes.unit * 21))
    columnSpacing: page.gap
    rowSpacing: page.gap
    uniformCellWidths: true

    Repeater {
        model: root.def.charts
        ChartCard {
            required property var modelData
            def: modelData
            page: root.page
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.columnSpan: modelData.wide || root.def.charts.length === 1 ? root.columns : 1
            Layout.fillHeight: true
        }
    }
}
