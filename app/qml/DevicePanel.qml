// Everything that is known about one connected device, whatever it is.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

InspectorFrame {
    id: root
    property string deviceId
    readonly property string page: Hardware.pageOf(device.kind)

    // Shows the device {id}. Called by InspectorFrame.
    function show(subject: var): void { deviceId = subject.id; }

    title: device.name
    subtitle: device.deviceId === "" ? i18n("No longer connected") : Hardware.typeName(device.kind, device.type)
    DeviceRef { id: device; device: root.deviceId }

    InspectorScroll {
        Controls.Button {
            objectName: "openDevicePage"
            visible: root.page !== "" && root.page !== applicationWindow().currentPage
            text: i18nc("%1 is the name of a page", "Open %1", Hardware.pages[root.page]?.title ?? "")
            onClicked: applicationWindow().open(root.page, {device: root.deviceId})
        }
        ReadingsFold { title: i18n("Current status"); device: root.deviceId; sections: ["live", "health", "total"] }
        ReadingsFold { title: i18n("Configuration"); device: root.deviceId; sections: ["configuration"] }
        ReadingsFold { Layout.bottomMargin: Sizes.unit; title: i18n("Hardware"); device: root.deviceId; sections: ["hardware"] }
    }
}
