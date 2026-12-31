// The page of one part of the computer, as Hardware.pages describes it. Every kind of hardware uses this file.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Page {
    id: root

    required property string topic      // a name of Hardware.pages
    property int tab: 0
    property string device: ""          // to start with; the user can choose another one

    readonly property var info: Hardware.pages[topic]
    readonly property var blocks: info.tabs?.[tab]?.blocks ?? info.blocks ?? []

    // What the blocks ask the page for.
    readonly property string deviceId: picker.current
    readonly property bool missing: deviceId === "" && Session.state === Session.Live   // unplugged, or never there
    readonly property string deviceName: picker.target.name
    readonly property string kind: picker.target.kind
    readonly property string type: picker.target.type
    // A reading as text; empty when there is none.
    function read(metric: string, device: var): string { return Session.revision >= 0 ? Session.text(device ?? deviceId, metric) : ""; }
    // A text of the description: written there, or made from readings.
    function text(source: var): string { return typeof source === "function" ? source(root) : source ?? ""; }

    // The details at the side belong to the device that was chosen: choosing another one closes them.
    property string lastDevice
    onDeviceIdChanged: {
        if (lastDevice !== "" && deviceId !== lastDevice)
            applicationWindow().closeInspector();
        lastDevice = deviceId;
    }

    title: info.title
    subtitle: info.subtitle
    topics: {
        const programs = blocks.some(block => block.type === "ProgramsBlock" || block.type === "UnlinkedBlock");
        return [topic].concat(info.topics ?? [], programs ? ["processes"] : []);
    }

    RowLayout {
        Layout.fillWidth: true
        visible: !root.info.noPicker && root.deviceId !== "" && (picker.count > 1 || root.deviceName !== root.title || identity.text !== "")
        spacing: Sizes.unit
        DevicePicker {
            id: picker
            visible: count > 1
            Layout.fillWidth: true
            Layout.maximumWidth: Sizes.unit * 32
            title: root.info.pickTitle ?? i18n("Device")
            kinds: root.info.kinds
            picked: root.device
        }
        PlainLabel {
            visible: picker.count <= 1 && text !== ""
            Layout.maximumWidth: implicitWidth + 1
            Layout.fillWidth: true
            text: root.deviceName === root.title ? "" : root.deviceName
            elide: Text.ElideRight
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.2
            font.weight: Font.DemiBold
        }
        PlainLabel {
            id: identity
            Layout.fillWidth: true
            text: (root.info.identity?.(root) ?? [root.info.state ? root.read(root.info.state) : ""]).filter(part => part !== "").join(" · ")
            elide: Text.ElideRight
            color: Kirigami.Theme.disabledTextColor
        }
    }
    Tabs {
        Layout.fillWidth: true
        visible: root.info.tabs !== undefined
        titles: (root.info.tabs ?? []).map(entry => entry.title)
        current: root.tab
        onChosen: index => root.tab = index
    }
    Repeater {
        model: root.blocks
        Loader {
            required property var modelData
            objectName: modelData.type
            Layout.fillWidth: true
            active: modelData.when === undefined || modelData.when(root)
            // A block that has nothing to show takes no place. It says so itself, as `shown`.
            visible: active && !root.missing && (item?.shown ?? true)
            Component.onCompleted: setSource(modelData.type + ".qml", {def: modelData, page: root})
            // The blocks of another tab come into view softly.
            NumberAnimation on opacity { from: 0; to: 1; duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic }
        }
    }
    PlainLabel {
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: Sizes.unit * 4
        visible: root.missing
        text: i18n("This computer reports no such device")
        color: Kirigami.Theme.disabledTextColor
    }
}
