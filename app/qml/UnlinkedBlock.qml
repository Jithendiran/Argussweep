// {type: "UnlinkedBlock"}: the part of an adapter's traffic that the table above cannot give to a program.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    id: root
    required property var def
    required property var page
    inset: Kirigami.Units.largeSpacing * 1.75

    ReadingRef { id: received; device: root.page.deviceId; metric: "net.receive.rate" }
    ReadingRef { id: sent; device: root.page.deviceId; metric: "net.send.rate" }
    ProcessModel { id: programs; device: root.page.deviceId; limit: 1 }
    // What is left of the traffic of the adapter after that of all programs, as text.
    function rest(all: real, column: string): string {
        // Both are measured at slightly different moments: never below nothing.
        return Session.formatter.number("net-bytes/s", Math.max(0, all - (programs.totals[column]?.number ?? 0)));
    }

    contentItem: RowLayout {
        spacing: Sizes.unit
        CardTitle {
            text: i18n("Not linked to an app")
            subtitle: i18n("What is left of the adapter's traffic: UDP, Linux itself, programs of other users, and connections that just ended.")
        }
        Repeater {
            model: ["receive", "send"]
            ColumnLayout {
                id: side
                required property string modelData
                readonly property bool receives: modelData === "receive"
                readonly property ReadingRef from: receives ? received : sent
                Layout.minimumWidth: Sizes.unit * 6
                Layout.maximumWidth: Sizes.unit * 6
                spacing: 0
                SmallLabel { Layout.fillWidth: true; horizontalAlignment: Text.AlignRight; text: side.from.label }
                PlainLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    font.features: {"tnum": 1}
                    font.weight: Font.DemiBold
                    text: side.from.known ? (Session.settings.choices, root.rest(side.from.number, side.modelData)) : "—"
                }
            }
        }
    }
}
