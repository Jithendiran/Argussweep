// Every program that runs, as a table that can be searched, sorted, grouped and filtered.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Page {
    id: root
    title: i18n("Apps and processes")
    subtitle: i18n("Compare resource use and inspect an individual app.")
    // What plays or records comes with the topic "media". The totals of the whole computer come with "memory".
    topics: ["processes", "memory"].concat(programs.show === ProcessModel.UsesMedia ? ["media"] : [])
    scrolls: false
    leastHeight: Sizes.unit * 24

    property alias search: programs.search
    property alias show: programs.show

    readonly property var filters: [
        {show: ProcessModel.Everything, text: i18n("All processes")}, {show: ProcessModel.Mine, text: i18n("My processes")},
        {show: ProcessModel.WithApps, text: i18n("Only apps")}, {show: ProcessModel.KernelThreads, text: i18n("Only the Linux kernel")},
        {show: ProcessModel.UsesSwap, text: i18n("With memory in swap")}, {show: ProcessModel.UsesDrives, text: i18n("Using drives")},
        {show: ProcessModel.UsesNetwork, text: i18n("Using the network")}, {show: ProcessModel.UsesGraphics, text: i18n("Using the graphics processor")},
        {show: ProcessModel.UsesNpu, text: i18n("Using the neural processor")}, {show: ProcessModel.UsesMedia, text: i18n("Using the camera or sound")}]

    ProcessModel {
        id: programs
        grouped: Session.settings.grouped
        holdOrder: table.hovered || table.menuOpen
    }

    Panel {
        Layout.fillWidth: true
        Layout.fillHeight: true
        inset: Kirigami.Units.largeSpacing * 1.5
        contentItem: ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            GridLayout {
                Layout.fillWidth: true
                columns: root.inner < Sizes.unit * 32 ? 1 : 2
                columnSpacing: Kirigami.Units.largeSpacing
                rowSpacing: Kirigami.Units.largeSpacing
                TableTools {
                    Layout.fillWidth: true
                    table: table
                    processes: programs
                    placeholder: i18n("Name, process ID or user")
                }
                Controls.ComboBox {
                    objectName: "processFilter"
                    Layout.preferredWidth: Sizes.unit * 13
                    Accessible.name: i18n("Show")
                    model: root.filters
                    textRole: "text"
                    currentIndex: root.filters.findIndex(filter => filter.show === programs.show)
                    onActivated: index => programs.show = root.filters[index].show
                }
            }
            ProcessTable {
                id: table
                Layout.fillWidth: true
                Layout.fillHeight: true
                name: "processes"
                processes: programs
                // The most important first while there is room for only some; everything, with related values beside each
                // other, when there is room for all.
                columns: width - nameWidth - barSpace >= all.length * narrowest ? all : main
                readonly property var main: ["cpu", "memory", "readRate", "writeRate", "gpu", "receive", "send", "user", "pid"]
                readonly property var all: ["cpu", "memory", "swap", "readRate", "writeRate", "readTotal", "writeTotal", "gpu", "gpuMemory",
                                            "receive", "send", "connections", "threads", "user", "pid"]
                available: ["cpu", "memory", "swap", "readRate", "writeRate", "readTotal", "writeTotal", "gpu", "gpuReserved", "gpuShared", "gpuMemory",
                            "receive", "send", "connections", "openFiles", "threads", "priority", "state", "user", "pid"]
                chosen: applicationWindow().inspectedProcess
                Accessible.name: root.title
                onOpened: process => applicationWindow().inspectProcess(process)
            }
            SmallLabel {
                objectName: "processCount"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: i18np("%1 process", "%1 processes", programs.processCount)
                      + (Session.admin.unlocked || programs.lockedCount === 0 ? "" : " · " + i18n("Some details of other users' programs are shown after unlocking."))
            }
        }
    }
}
