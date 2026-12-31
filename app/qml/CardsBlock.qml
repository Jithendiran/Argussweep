// {type: "CardsBlock", cards: [...]}: lists of readings beside each other. The fields of a card are explained in ReadingsCard.qml.
import QtQuick
import QtQuick.Layouts
import io.github.jithendiran.Argussweep

GridLayout {
    id: root
    required property var def
    required property var page
    columns: Math.min(2, def.cards.length, page.columnsFor(Sizes.unit * 21))
    columnSpacing: page.gap
    rowSpacing: page.gap
    uniformCellWidths: true

    Repeater {
        model: root.def.cards
        ReadingsCard {
            required property var modelData
            def: modelData
            pageDevice: root.page.deviceId
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.fillHeight: true
        }
    }
}
