// The colours of the data. Everything else (backgrounds, text, fonts, selection) comes from the desktop's theme.
// Data needs colours of its own: with a grey accent colour every graph would be grey and look the same.
// Each part of the computer keeps its colour everywhere. Chosen for contrast and colour blindness, for light and dark.
pragma Singleton
import QtQuick
import org.kde.kirigami as Kirigami

QtObject {
    id: root

    readonly property SystemPalette palette: SystemPalette {}
    readonly property bool dark: palette.window.hslLightness < 0.5

    readonly property color blue: dark ? "#338ced" : "#257de0"
    readonly property color orange: dark ? "#e76624" : "#f47230"
    readonly property color aqua: dark ? "#00a888" : "#00b894"
    readonly property color yellow: dark ? "#d28e05" : "#f2a600"
    readonly property color magenta: dark ? "#e24d8b" : "#ee7fac"
    readonly property color green: dark ? "#0aac23" : "#008a17"
    readonly property color violet: dark ? "#9887ef" : "#6a4ce2"
    readonly property color red: dark ? "#eb6263" : "#ec4647"

    readonly property color neutral: dark ? "#a3a7ae" : "#6b7078"  // for what is no part of the computer

    readonly property var topics: ({
        cpu: blue, memory: violet, gpu: magenta, npu: yellow, storage: orange, network: aqua,
        media: violet, sensors: red, power: green, usb: blue, bluetooth: blue, processes: blue, kernel: green,
        services: neutral, program: neutral, apps: neutral
    })

    // The colour of a topic, the same one everywhere in the app.
    function of(topic: string): color { return topics[topic] ?? blue; }
    // How full something is: its own colour, until it gets tight.
    function level(topic: string, percent: real): color {
        return percent >= 95 ? Kirigami.Theme.negativeTextColor : percent >= 85 ? Kirigami.Theme.neutralTextColor : of(topic);
    }
}
