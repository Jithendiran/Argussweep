// Everything one drive says about its own health.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

InspectorFrame {
    id: root
    property string disk: ""   // the kernel's name, such as "sda"
    readonly property string health: disk === "" ? "" : "health:" + disk

    // Counts that should be 0. A cable's errors say nothing against the drive.
    readonly property list<string> errors: ["disk.uncorrectable", "disk.pending", "disk.unreadable", "disk.reallocated", "disk.media_errors", "disk.cable_errors"]
    readonly property list<string> attention: Session.revision < 0 ? [] : Array.from(errors).filter(metric => metric !== "disk.cable_errors" && Session.number(health, metric) > 0)

    // Shows the drive {disk, name}. Called by InspectorFrame.
    function show(subject: var): void {
        disk = subject.disk;
        title = subject.name;
    }
    subtitle: verdict.known ? verdict.value : ""
    ReadingRef { id: verdict; device: root.health; metric: "disk.health" }

    InspectorScroll {
        ReadingsFold { title: i18n("Needs attention"); device: root.health; metrics: root.attention; explained: true }
        ReadingsFold { title: i18n("Errors"); device: root.health; metrics: Array.from(root.errors).filter(metric => !root.attention.includes(metric)) }
        ReadingsFold {
            title: i18n("Use")
            device: root.health
            metrics: ["disk.temperature", "disk.power_on", "disk.power_cycles", "disk.unsafe_shutdowns", "disk.life_left", "disk.spare",
                      "disk.life.written", "disk.life.read", "disk.selftest", "disk.firmware"]
        }
        // The drive's own table: long, and the names are the makers'.
        Panel {
            Layout.fillWidth: true
            Layout.bottomMargin: Sizes.unit
            inset: Kirigami.Units.smallSpacing
            visible: lines.count > 0
            DeviceListModel { id: lines; kinds: ["drive-value"]; parentDevice: root.health || "none" }
            contentItem: Fold {
                objectName: "driveTable"
                title: i18n("Every value the drive reports")
                side: String(lines.count)
                ColumnLayout {
                    spacing: 0
                    Repeater {
                        model: lines
                        ReadingRow {
                            required property string name
                            required property string mainValue
                            required property string summary
                            Layout.fillWidth: true
                            label: name
                            value: mainValue
                            status: 0
                            isPrivate: false
                            help: summary
                            source: ""
                        }
                    }
                }
            }
        }
    }
}
