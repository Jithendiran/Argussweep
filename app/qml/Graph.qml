// The recent history of one reading, or of a few that share a unit. The lines glide: they flow to the left all the time,
// one reading behind, and the newest value slides in from the right. Where the desktop's animations are off, they step
// once for each reading instead.
import QtQuick
import QtQuick.Shapes
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Item {
    id: root

    property string device
    // {metric, tone, device, label}: `tone` is a part of the computer in Tones.qml, `device` another one than the graph's.
    property var lines: []
    property string unit
    property bool axis: false       // values at the side and the time below
    property bool zoom: false       // for small percentages: does not always reach up to 100
    property bool interactive: true // shows the value under the pointer
    property real lineWidth: 2

    readonly property int windowMs: Session.settings.historySeconds * 1000
    readonly property bool drawn: series.some(samples => samples.length > 1)
    property var series: []
    readonly property bool glides: Kirigami.Units.longDuration > 0
    // How much time the width stands for. Gliding, one reading less than is kept: that one is what slides.
    readonly property int spanMs: glides ? Math.max(Session.settings.intervalMs, windowMs - Session.settings.intervalMs) : windowMs
    property real slide: 0      // how far right of its place the line is drawn now
    property real readAt: 0     // Session.history.now of `series`
    readonly property real highest: series.reduce((most, samples) => samples.reduce((a, sample) => Math.max(a, sample.y), most), 0)
    // Percentages always use the whole height; other values use the next round number above the highest one in view.
    // The unit settings are named here and in label(), so that a change of them is drawn at once.
    readonly property list<int> units: Session.settings.choices
    readonly property real ceiling: unit === "percent" ? (zoom ? [5, 10, 20, 50].find(step => highest * 1.05 <= step) ?? 100 : 100)
                                                       : (units, Session.formatter.ceiling(unit, highest * 1.05))

    readonly property real plotLeft: axis ? Math.ceil(Math.max(topText.advanceWidth, middleText.advanceWidth)) + 2 + Kirigami.Units.largeSpacing : 0
    readonly property real plotWidth: Math.max(1, width - plotLeft)
    readonly property real plotTop: axis ? topLabel.height / 2 : lineWidth
    readonly property real plotHeight: Math.max(1, height - plotTop - (axis ? timeLabel.height * 1.5 : 0))

    implicitHeight: Sizes.unit * 5
    Accessible.role: Accessible.Chart

    // Round numbers need no ".0".
    function label(value: real): string { return units && Session.formatter.number(unit, value).replace(/[.,]0(?=\D|$)/, ""); }
    // Takes the numbers of every line from the history.
    function refresh(): void {
        flow.stop();
        slide = 0;
        readAt = Session.history.now;
        series = lines.map(line => Session.history.samples(line.device ?? device, line.metric, Session.settings.historySeconds));
    }
    // A new reading: the line stays where it is seen, and flows on to its new place at an even speed.
    function advance(): void {
        const perMs = plotWidth / spanMs;
        const behind = Math.min(slide + (Session.history.now - readAt) * perMs, 2 * Session.settings.intervalMs * perMs);
        refresh();
        if (!glides || behind <= 0)
            return;
        slide = behind;
        flow.duration = Math.round(behind / perMs);
        flow.start();
    }
    // Where a moment lies on the graph, from its age in milliseconds.
    function xAt(age: real): real { return plotLeft + plotWidth * (1 - age / spanMs); }
    // Where a value lies on the graph. Values above the scale stay at its top.
    function yAt(value: real): real { return plotTop + plotHeight * (1 - Math.max(0, Math.min(1, value / ceiling))); }

    // A smooth line through every value. It never swings above or below the values beside it, so it shows nothing
    // that was not measured (monotone cubic interpolation).
    function line(samples: var): string {
        const count = samples.length;
        if (count < 2)
            return "";
        const x = samples.map(sample => xAt(sample.x)), y = samples.map(sample => yAt(sample.y));
        const steps = [], slopes = [];
        for (let i = 0; i < count - 1; ++i) {
            const step = x[i + 1] - x[i];
            steps.push(step);
            slopes.push((y[i + 1] - y[i]) / step);
        }
        const tangent = i => {
            if (i === 0 || i === count - 1)
                return slopes[Math.min(i, count - 2)];
            const a = slopes[i - 1], b = slopes[i];
            if (a * b <= 0)
                return 0;
            const w1 = 2 * steps[i] + steps[i - 1], w2 = steps[i] + 2 * steps[i - 1];
            return (w1 + w2) / (w1 / a + w2 / b);
        };
        let path = `M ${x[0].toFixed(1)} ${y[0].toFixed(1)}`;
        for (let i = 0; i < count - 1; ++i) {
            const step = steps[i];
            path += ` C ${(x[i] + step / 3).toFixed(1)} ${(y[i] + tangent(i) * step / 3).toFixed(1)}`
                  + ` ${(x[i + 1] - step / 3).toFixed(1)} ${(y[i + 1] - tangent(i + 1) * step / 3).toFixed(1)}`
                  + ` ${x[i + 1].toFixed(1)} ${y[i + 1].toFixed(1)}`;
        }
        return path;
    }

    onDeviceChanged: refresh()
    onLinesChanged: refresh()
    onWindowMsChanged: refresh()
    onVisibleChanged: if (visible) refresh()
    Component.onCompleted: refresh()
    Connections {
        target: Session.history
        enabled: root.visible
        function onChanged() { root.advance(); }
    }
    NumberAnimation {
        id: flow
        target: root
        property: "slide"
        to: 0
    }

    // The space for the values at the side, for the longer of the two texts.
    TextMetrics {
        id: topText
        font: Kirigami.Theme.smallFont
        text: root.label(root.ceiling)
    }
    TextMetrics {
        id: middleText
        font: Kirigami.Theme.smallFont
        text: root.label(root.ceiling / 2)
    }

    Repeater {
        model: root.axis ? 5 : 0
        Rectangle {
            required property int index
            x: root.plotLeft
            width: root.plotWidth
            height: 1
            y: Math.round(root.plotTop + root.plotHeight * index / 4)
            color: Qt.alpha(Kirigami.Theme.textColor, index === 4 ? 0.2 : 0.07)
        }
    }
    // Without values at the side: the top, the middle and the bottom, so that one sees how high the line could go.
    Repeater {
        model: root.axis ? 0 : root.interactive ? 3 : 1
        Rectangle {
            required property int index
            width: root.width
            height: 1
            y: Math.round(root.plotTop + root.plotHeight * (1 - index / 2))
            color: Qt.alpha(Kirigami.Theme.textColor, index === 0 ? 0.14 : 0.06)
        }
    }
    SmallLabel {
        id: topLabel
        visible: root.axis
        width: root.plotLeft - Kirigami.Units.largeSpacing
        horizontalAlignment: Text.AlignRight
        text: topText.text
        y: root.plotTop - height / 2
    }
    SmallLabel {
        visible: root.axis
        width: topLabel.width
        horizontalAlignment: Text.AlignRight
        text: middleText.text
        y: root.plotTop + root.plotHeight / 2 - height / 2
    }
    SmallLabel {
        visible: root.axis
        width: topLabel.width
        horizontalAlignment: Text.AlignRight
        text: "0"
        y: root.plotTop + root.plotHeight - height / 2
    }
    SmallLabel {
        id: timeLabel
        visible: root.axis
        x: root.plotLeft
        y: root.height - height
        text: root.ago(root.windowMs)
    }
    SmallLabel {
        visible: root.axis
        x: root.plotLeft + (root.plotWidth - width) / 2
        y: root.height - height
        text: root.ago(root.windowMs / 2)
    }
    SmallLabel {
        visible: root.axis
        x: root.width - width
        y: root.height - height
        text: i18nc("the newest value of a graph", "Now")
    }

    // The age of a point in words, under the pointer.
    function ago(ms: real): string {
        const seconds = Math.round(ms / 1000);
        return seconds < 60 ? i18n("%1 s ago", seconds) : i18n("%1 min ago", Math.round(seconds / 6) / 10);
    }

    // Nothing is drawn outside the plot, also not the oldest value, which can be a moment older than the graph shows.
    Item {
        x: root.plotLeft
        y: root.plotTop - root.lineWidth
        width: root.plotWidth
        height: root.plotHeight + root.lineWidth * 2
        clip: true
        // The lines and the areas below them move as one.
        Item {
            x: -parent.x + root.slide
            y: -parent.y
            width: root.width
            height: root.height
            Repeater {
                model: root.lines.length
                Item {
                    id: plot
                    required property int index
                    readonly property color tone: Tones.of(root.lines[index].tone)
                    readonly property var samples: root.series[index] ?? []
                    readonly property string curve: root.line(samples)
                    readonly property real ground: root.plotTop + root.plotHeight
                    anchors.fill: parent
                    visible: curve !== ""
                    // The area and the line are drawn in different ways: the way that gives smooth lines leaves holes in areas
                    // with steep sides. The rough edge of the area is under the line.
                    Shape {
                        anchors.fill: parent
                        visible: plot.index === 0   // areas on top of each other would hide what is behind them
                        preferredRendererType: Shape.GeometryRenderer
                        ShapePath {
                            strokeWidth: -1
                            fillGradient: LinearGradient {
                                y1: root.plotTop
                                y2: plot.ground
                                GradientStop { position: 0; color: Qt.alpha(plot.tone, root.lines.length > 1 ? 0.2 : 0.32) }
                                GradientStop { position: 1; color: Qt.alpha(plot.tone, 0.02) }
                            }
                            PathSvg { path: plot.curve === "" ? "" : `${plot.curve} L ${root.xAt(plot.samples[plot.samples.length - 1].x)} ${plot.ground} L ${root.xAt(plot.samples[0].x)} ${plot.ground} Z` }
                        }
                    }
                    Shape {
                        anchors.fill: parent
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            strokeWidth: root.lineWidth
                            strokeColor: plot.tone
                            fillColor: "transparent"
                            capStyle: ShapePath.RoundCap
                            joinStyle: ShapePath.RoundJoin
                            PathSvg { path: plot.curve }
                        }
                    }
                }
            }
        }
    }

    // The value under the pointer.
    HoverHandler {
        id: pointer
        enabled: root.interactive
    }
    Item {
        id: hint
        readonly property real cursorAge: pointer.hovered ? (1 - (pointer.point.position.x - root.slide - root.plotLeft) / root.plotWidth) * root.spanMs : -1
        readonly property real age: {
            if (!pointer.hovered || cursorAge < 0 || cursorAge > root.windowMs)
                return -1;
            let nearest = -1;
            for (const samples of root.series) {
                if (samples.length === 0 || cursorAge > samples[0].x)
                    continue;
                for (const sample of samples)
                    if (nearest < 0 || Math.abs(sample.x - cursorAge) < Math.abs(nearest - cursorAge))
                        nearest = sample.x;
            }
            return nearest;
        }
        readonly property var samples: age < 0 ? [] : root.series.map(series => series.find(sample => sample.x === age) ?? null)
        readonly property real at: root.xAt(age) + root.slide
        visible: age >= 0
        anchors.fill: parent
        Rectangle {
            x: hint.at
            y: root.plotTop
            width: 1
            height: root.plotHeight
            color: Qt.alpha(Kirigami.Theme.textColor, 0.35)
        }
        Repeater {
            model: hint.visible ? root.lines.length : 0
            Rectangle {
                required property int index
                width: 9
                height: 9
                radius: 4.5
                x: hint.at - 4.5
                visible: hint.samples[index] != null
                y: visible ? root.yAt(hint.samples[index].y) - 4.5 : 0
                color: Tones.of(root.lines[index].tone)
                border.width: 2
                border.color: Tones.palette.base
            }
        }
        Rectangle {
            width: hintText.implicitWidth + Kirigami.Units.largeSpacing * 2
            height: hintText.implicitHeight + Kirigami.Units.smallSpacing * 2
            x: Math.max(0, Math.min(root.width - width, hint.at + (hint.at > root.width / 2 ? -width - 10 : 10)))
            y: root.plotTop
            radius: Kirigami.Units.cornerRadius
            color: Tones.palette.base
            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.2)
            PlainLabel {
                id: hintText
                anchors.centerIn: parent
                font: Kirigami.Theme.smallFont
                text: hint.visible ? hint.samples.map(sample => sample == null ? "—" : Session.formatter.number(root.unit, sample.y)).join(" / ")
                                     + "  ·  " + (hint.age < 500 ? i18n("now") : root.ago(hint.age)) : ""
            }
        }
    }
}
