// Readings to unfold: {title, metrics, sections, onlyKnown, kinds}. `kinds`: also the parts of the device of these kinds,
// one line each, such as the further sensors of a drive. Not there when there is nothing to unfold.
import QtQuick
import QtQuick.Layouts
import io.github.jithendiran.Argussweep

Fold {
    id: root
    required property var def
    required property string device
    title: def.title
    visible: readings.count + parts.count > 0

    readonly property ReadingListModel readings: ReadingListModel {
        deviceId: root.device
        metrics: root.def.metrics ?? []
        sections: root.def.sections ?? (root.def.metrics === undefined ? ["none"] : [])
        onlyKnown: root.def.onlyKnown ?? false
    }
    readonly property DeviceListModel parts: DeviceListModel {
        kinds: root.def.kinds ?? []
        parentDevice: root.device
    }
    ColumnLayout {
        spacing: 0
        ReadingRows { model: root.readings }
        Repeater {
            model: root.parts
            ReadingRow {
                required property string name
                required property string mainValue
                Layout.fillWidth: true
                label: name
                value: mainValue
                status: 0
                isPrivate: false
                help: i18n("A further sensor inside this device.")
                source: ""
            }
        }
    }
}
