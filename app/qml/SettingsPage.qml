// The user's choices. Each is saved at once.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Page {
    id: root
    title: i18n("Settings")
    subtitle: i18n("Choose how readings and measurements are displayed.")

    // A list to pick one value from: {text, value} each.
    component Picker: Controls.ComboBox {
        property var chosen
        Layout.preferredWidth: Math.min(Sizes.unit * 14, root.inner * 0.45)
        textRole: "text"
        valueRole: "value"
        // Selects the entry with the chosen value.
        function follow(): void { currentIndex = model.findIndex(entry => entry.value === chosen); }
        onChosenChanged: follow()
        onModelChanged: follow()
        Component.onCompleted: follow()
    }

    // How amounts of one kind are written: the way of counting, and whether always in the same size.
    component AmountRow: SettingRow {
        id: row
        required property int choice      // the choice of the size comes right after it
        required property string unit     // the unit name of the formatter
        required property real example
        property bool perSecond: false
        property bool bits: false
        explanation: (Session.settings.choices, i18n("For example %1", Session.formatter.number(unit, example)))
        Picker {
            objectName: "choice" + row.choice
            Accessible.name: row.title
            model: [0, 1].concat(row.bits ? [2] : []).reduce((all, unit) => {
                const names = Array.from(Session.formatter.sizeNames(unit, row.perSecond));
                return all.concat([{text: i18nc("%1 are units", "Automatic · %1", names.slice(0, 3).join(", ")), value: unit * 10}],
                                  names.map((name, size) => ({text: i18nc("%1 is a unit", "Always %1", name), value: unit * 10 + size + 1})));
            }, [])
            chosen: Session.settings.choices[row.choice] * 10 + Session.settings.choices[row.choice + 1]
            onActivated: {
                const value = currentValue;   // the first change below moves the list
                Session.settings.setChoice(row.choice, Math.floor(value / 10));
                Session.settings.setChoice(row.choice + 1, value % 10);
            }
        }
    }

    SettingsCard {
        title: i18n("Sampling and graph history")
        SettingRow {
            title: i18n("Refresh interval")
            explanation: i18n("How often readings are updated. Shorter uses a little more of the processor.")
            Picker {
                objectName: "interval"
                Accessible.name: i18n("Refresh interval")
                model: [{text: i18n("Half a second"), value: 500}, {text: i18n("1 second"), value: 1000}, {text: i18n("2 seconds"), value: 2000}, {text: i18n("5 seconds"), value: 5000}]
                chosen: Session.settings.intervalMs
                onActivated: Session.settings.intervalMs = currentValue
            }
        }
        SettingRow {
            title: i18n("Graph history")
            explanation: i18n("How long readings stay in memory while the app is open")
            Picker {
                objectName: "historySeconds"
                Accessible.name: i18n("Graph history")
                model: [{text: i18n("30 seconds"), value: 30}, {text: i18n("1 minute"), value: 60}, {text: i18n("2 minutes"), value: 120}, {text: i18n("5 minutes"), value: 300}]
                chosen: Session.settings.historySeconds
                onActivated: Session.settings.historySeconds = currentValue
            }
        }
    }
    SettingsCard {
        title: i18n("Measurement units")
        Fold {
            title: i18n("Understanding data units")
            ColumnLayout {
                spacing: Kirigami.Units.largeSpacing
                component Help: PlainLabel { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Kirigami.Theme.disabledTextColor }
                Help { text: i18n("Bits and bytes: a byte (B) has 8 bits. Network speeds are usually given in bits per second, so 8 Mbit/s are 1 MB/s.") }
                Help { text: i18n("Decimal: k means 1,000 and M means 1,000,000. Makers of drives count like this.") }
                Help { text: i18n("Binary: Ki means 1,024 and Mi means 1,048,576. Memory is counted like this.") }
            }
        }
        SettingRow {
            title: i18n("Temperature")
            explanation: i18n("Used for all temperature readings")
            Picker {
                objectName: "choice" + Settings.Temperature
                Accessible.name: i18n("Temperature")
                model: [{text: i18n("Celsius · °C"), value: 0}, {text: i18n("Fahrenheit · °F"), value: 1}, {text: i18n("Kelvin · K"), value: 2}]
                chosen: Session.settings.choices[Settings.Temperature]
                onActivated: Session.settings.setChoice(Settings.Temperature, currentValue)
            }
        }
        AmountRow { title: i18n("Network speed"); choice: Settings.NetworkSpeedUnit; unit: "net-bytes/s"; example: 12.5e6; perSecond: true; bits: true }
        AmountRow { title: i18n("Memory sizes"); choice: Settings.MemoryUnit; unit: "bytes"; example: 5 * 1024 * 1024 * 1024 }
        AmountRow { title: i18n("Drive and file sizes"); choice: Settings.StorageUnit; unit: "data-bytes"; example: 512e9 }
        AmountRow { title: i18n("Drive speed"); choice: Settings.DriveSpeedUnit; unit: "bytes/s"; example: 150e6; perSecond: true; bits: true }
        SettingRow {
            title: i18n("Processor and graphics speed")
            explanation: i18n("Clock frequency")
            Picker {
                objectName: "choice" + Settings.Frequency
                Accessible.name: i18n("Processor and graphics speed")
                model: [{text: i18n("Automatic"), value: 0}, {text: "MHz", value: 1}, {text: "GHz", value: 2}]
                chosen: Session.settings.choices[Settings.Frequency]
                onActivated: Session.settings.setChoice(Settings.Frequency, currentValue)
            }
        }
    }
    SettingsCard {
        title: i18n("Process tables")
        SettingRow {
            title: i18n("Count each processor thread as 100%")
            explanation: i18n("100% then means one busy thread, not the whole processor")
            Controls.Switch {
                objectName: "cpuPerThread"
                Accessible.name: i18n("Count each processor thread as 100%")
                checked: Session.settings.cpuPerThread
                onToggled: Session.settings.cpuPerThread = checked
            }
        }
        SettingRow {
            title: i18n("Show column totals")
            explanation: i18n("A last line, for the columns that can be added up truthfully")
            Controls.Switch {
                objectName: "columnTotalsSwitch"
                Accessible.name: i18n("Show column totals")
                checked: Session.settings.columnTotals
                onToggled: Session.settings.columnTotals = checked
            }
        }
    }
    SettingsCard {
        visible: Session.admin.unlocked
        title: i18n("Protected details")
        SettingRow {
            title: i18n("Lock automatically after")
            explanation: i18n("Protected details are hidden again when the time is over")
            Controls.SpinBox {
                objectName: "lockMinutes"
                Accessible.name: i18n("Lock automatically after, in minutes")
                editable: true
                from: 1
                to: 10
                value: Session.settings.lockMinutes
                onValueModified: Session.settings.lockMinutes = value
            }
            PlainLabel { text: i18nc("minutes", "min") }
        }
    }
    SmallLabel {
        Layout.bottomMargin: Sizes.unit
        text: i18n("Light or dark, fonts and app icons follow your desktop.")
    }
}
