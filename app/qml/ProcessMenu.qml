// What can be done with a process, or with all processes of an app.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Item {
    id: root

    readonly property bool open: actions.shown || collection.shown || threads.visible

    // At the pointer, or below `button` when that opened it.
    function openFor(model: ProcessModel, row: int, program: string, group: bool, paused: bool, nice: int, button: Item): void {
        // The processes are taken now: rows may move while the menu is open.
        actions.keys = model.keysOf(row);
        if (actions.keys.length === 0) {
            collection.open(button);
            return;
        }
        actions.name = program;
        actions.paused = paused;
        actions.nice = group ? NaN : nice;
        actions.open(button);
    }

    DesktopMenu {
        id: collection
        MenuEntry { text: i18n("Many unrelated processes. Open the group and choose one."); enabled: false }
    }
    DesktopMenu {
        id: actions
        property string name
        property var keys: []
        property bool paused
        property real nice   // not a number for an app: its processes can differ
        // Does one of the actions of core/process/control.h to the processes of the row.
        function act(action: string, argument = ""): void { Session.processActions.run(name, keys, action, argument); }

        MenuEntry { text: i18n("Quit"); iconName: "window-close"; onTriggered: actions.act("quit") }
        MenuEntry { text: i18n("Force quit…"); iconName: "process-stop"; onTriggered: applicationWindow().forceQuitDialog.ask(actions.name, actions.keys) }
        MenuEntry { separator: true }
        MenuEntry {
            text: actions.paused ? i18n("Continue") : i18n("Pause")
            iconName: actions.paused ? "media-playback-start" : "media-playback-pause"
            onTriggered: actions.act(actions.paused ? "resume" : "pause")
        }
        DesktopMenu {
            title: i18n("Priority")
            iconName: Hardware.iconName("priority")
            component Level: MenuEntry {
                required property int nice
                checkable: true
                checked: actions.nice === nice
                onTriggered: actions.act("set-priority", String(nice))
            }
            Level { nice: -5; text: i18n("High (needs administrator)") }
            Level { nice: 0; text: i18n("Normal") }
            Level { nice: 10; text: i18n("Low") }
            Level { nice: 19; text: i18n("Only when idle") }
        }
        MenuEntry { text: i18n("Processor threads…"); iconName: Hardware.iconName("cpu"); onTriggered: threads.open() }
    }

    AppDialog {
        id: threads
        parent: root.Controls.Overlay.overlay
        title: i18n("Processor threads for %1", Session.formatter.plain(actions.name))
        subtitle: i18n("Which threads it may use, for example 0-3 or 0,2,4. It keeps this until it ends.")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onOpened: {
            threadList.clear();
            threadList.forceActiveFocus();
        }
        onAccepted: actions.act("set-threads", threadList.text)
        Controls.TextField {
            id: threadList
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            placeholderText: "0-3"
            validator: RegularExpressionValidator { regularExpression: /\d+(-\d+)?(,\d+(-\d+)?)*/ }
            onAccepted: threads.accept()
        }
    }
}
