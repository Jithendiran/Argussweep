// {type: "HealthBlock"}: what a drive says about its own health. Not there for a drive that says nothing.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    id: root
    required property var def
    required property var page
    readonly property string disk: page.deviceId.slice("disk:".length)

    inset: Kirigami.Units.largeSpacing * 1.75
    readonly property bool shown: health.deviceId !== ""
    DeviceRef { id: health; device: "health:" + root.disk }
    ReadingRef { id: verdict; device: health.deviceId; metric: "disk.health" }
    ReadingRef { id: urgency; device: health.deviceId; metric: "disk.health_level" }  // 0 good, 1 watch, 2 act now

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        RowLayout {
            CardTitle { text: i18n("Drive health") }
            Controls.Button {
                text: i18n("All values…")
                onClicked: applicationWindow().inspectDrive(root.disk, root.page.deviceName)
            }
        }
        PlainLabel {
            Layout.fillWidth: true
            visible: verdict.known
            text: verdict.value
            wrapMode: Text.Wrap
            color: urgency.number >= 2 ? Kirigami.Theme.negativeTextColor : urgency.number >= 1 ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.positiveTextColor
            font.weight: Font.DemiBold
        }
        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: -Kirigami.Units.largeSpacing
            Layout.rightMargin: -Kirigami.Units.largeSpacing
            columns: root.availableWidth > Sizes.unit * 40 ? 2 : 1
            columnSpacing: root.page.gap
            rowSpacing: 0
            uniformCellWidths: true
            Repeater {
                model: ReadingListModel { deviceId: health.deviceId; metrics: Hardware.healthMetrics; onlyKnown: true }
                ReadingRow { Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop }
            }
        }
    }
}
