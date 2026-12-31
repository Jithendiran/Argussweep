// The details of one service, and what can be done with it.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

InspectorFrame {
    id: root
    property string serviceId
    property string name

    // Shows the service {id, name, title}. Called by InspectorFrame.
    function show(subject: var): void {
        serviceId = subject.id;
        name = subject.name;
        title = subject.title;
    }

    InspectorScroll {
        PlainLabel {
            Layout.fillWidth: true
            visible: found.count === 0 && Session.state === Session.Live
            text: i18n("systemd no longer knows this service")
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
        }
        Repeater {
            // The list knows how to follow a service. Others with these words in their name are not shown.
            model: ServiceModel { id: found; show: ServiceModel.Everything; search: root.name }
            Loader {
                id: slot
                required property var model
                required property string serviceId
                Layout.fillWidth: true
                active: serviceId === root.serviceId
                visible: active
                sourceComponent: ColumnLayout {
                    spacing: Kirigami.Units.largeSpacing
                    readonly property bool paused: slot.model.paused
                    component Fact: ReadingRow { Layout.fillWidth: true; status: 0; isPrivate: false }
                    SmallLabel { Layout.fillWidth: true; Layout.leftMargin: Kirigami.Units.smallSpacing; text: slot.model.description; wrapMode: Text.Wrap }
                    Panel {
                        Layout.fillWidth: true
                        inset: Kirigami.Units.smallSpacing
                        contentItem: ColumnLayout {
                            spacing: 0
                            Fact { label: i18n("State"); value: slot.model.state; help: i18n("What the service is doing."); source: slot.model.paused ? "systemd FreezerState" : "systemd ListUnits" }
                            Fact { label: i18n("Detail"); value: slot.model.detail; help: i18n("What the service is doing, in systemd's own word."); source: "systemd ListUnits" }
                            Fact { label: i18n("Memory"); value: slot.model.memory; help: i18n("Memory of all processes of this service, with the files it keeps in memory."); source: "cgroup memory.current" }
                            Fact { label: i18n("Belongs to"); value: Hardware.ownerName(slot.model.scope); help: i18n("Services of the computer serve everyone. Yours run only while you are signed in."); source: "systemd" }
                            Fact { label: i18n("Unit"); value: slot.model.name; help: i18n("The name systemd uses for it."); source: "systemd ListUnits" }
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.largeSpacing
                        component Act: Controls.Button {
                            required property string verb
                            objectName: "service-" + verb
                            onClicked: applicationWindow().changeService(slot.model.name, slot.model.scope, verb)
                        }
                        Act { verb: "start"; text: i18n("Start"); visible: !slot.model.running && !parent.parent.paused }
                        Act { verb: "continue"; text: i18n("Continue"); visible: slot.model.paused }
                        Act { verb: "restart"; text: i18n("Restart…"); enabled: slot.model.running && !slot.model.paused }
                        Act { verb: "stop"; text: i18n("Stop…"); enabled: slot.model.running && !slot.model.paused }
                    }
                    SmallLabel { Layout.fillWidth: true; visible: slot.model.paused; text: i18n("Continue it before you stop or restart it."); wrapMode: Text.Wrap }
                    SmallLabel { Layout.fillWidth: true; visible: slot.model.scope !== "user"; text: i18n("Changing a service of the computer asks for an administrator's password."); wrapMode: Text.Wrap }
                }
            }
        }
    }
}
