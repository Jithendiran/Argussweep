// Which device a page or card shows. Keeps the choice by its id: also when devices come and go, or change places.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

RowLayout {
    id: root
    property string title
    property var kinds: []
    property string picked: ""   // by hand
    readonly property alias current: target.deviceId
    readonly property alias count: devices.count
    readonly property alias target: target

    spacing: Kirigami.Units.largeSpacing

    DeviceListModel { id: devices; kinds: root.kinds }
    DeviceRef {
        id: target
        // Unplugged: back to the first device that is left.
        device: root.picked !== "" && (devices.count, devices.rowOf(root.picked) >= 0) ? root.picked : "first:" + root.kinds.join(",")
    }
    PlainLabel { text: root.title; color: Kirigami.Theme.disabledTextColor }
    Controls.ComboBox {
        id: box
        objectName: "devicePicker"
        Layout.fillWidth: true
        Layout.maximumWidth: Sizes.unit * 24
        model: devices
        textRole: "name"
        Accessible.name: root.title
        displayText: target.name
        onActivated: index => root.picked = devices.idAt(index)
        // Selects the device that is shown, after the list or the device has changed.
        function follow(): void { currentIndex = devices.rowOf(target.deviceId); }
        onCountChanged: follow()
        Connections {
            target: target
            function onChanged() { box.follow(); }
        }
        Component.onCompleted: follow()
    }
}
