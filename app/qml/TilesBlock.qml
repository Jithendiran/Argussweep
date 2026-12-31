// {type: "TilesBlock", tiles: [{metric, title, note, device}]}: the numbers one opens the page for.
// `title`: instead of the name of the reading. `note`: a text, or a function of the page. `device`: another one than the page's.
import QtQuick
import QtQuick.Layouts
import io.github.jithendiran.Argussweep

GridLayout {
    id: root
    required property var def
    required property var page
    readonly property int most: page.columnsFor(Sizes.unit * 9)
    columns: most >= def.tiles.length ? def.tiles.length : most >= 2 ? 2 : 1
    columnSpacing: page.gap
    rowSpacing: page.gap
    uniformCellWidths: true

    Repeater {
        model: root.def.tiles
        Tile {
            required property var modelData
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            text: modelData.title ?? reading.label
            value: reading.value
            note: root.page.text(modelData.note)
            help: reading.help
            ReadingRef {
                id: reading
                device: modelData.device ?? root.page.deviceId
                metric: modelData.metric
            }
        }
    }
}
