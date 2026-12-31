// A titled list of readings of one device:
//     {title, subtitle, device, metrics, sections, onlyKnown, more: [...], pick, pickTitle}
// `metrics` in this order, then every other reading of these `sections` (core/metrics.def says which reading is in which).
// `device`: another one than the page's. `more`: readings to unfold, see MoreReadings.qml; they are not repeated above.
// `pick`: kinds of devices to choose one from, inside the card. A card with nothing to say is not there.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    id: root
    required property var def
    required property string pageDevice
    readonly property string device: def.pick ? picker.current : def.device ?? pageDevice

    inset: Kirigami.Units.largeSpacing * 1.75
    visible: readings.count > 0

    ReadingListModel {
        id: readings
        deviceId: root.device
        metrics: root.def.metrics ?? []
        sections: root.def.sections ?? []
        hidden: (root.def.more ?? []).reduce((all, more) => all.concat(more.metrics ?? []), [])
        onlyKnown: root.def.onlyKnown ?? false
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        CardTitle {
            text: root.def.title
            subtitle: root.def.subtitle ?? ""
        }
        DevicePicker {
            id: picker
            visible: root.def.pick !== undefined && count > 1
            title: root.def.pickTitle ?? ""
            kinds: root.def.pick ?? []
        }
        ReadingRows {
            Layout.leftMargin: -Kirigami.Units.largeSpacing
            Layout.rightMargin: -Kirigami.Units.largeSpacing
            model: readings
        }
        Repeater {
            model: root.def.more ?? []
            MoreReadings {
                required property var modelData
                def: modelData
                device: root.device
            }
        }
        // Beside a higher card the room stays empty below, and the lines are not spread apart.
        Item { Layout.fillHeight: true }
    }
}
