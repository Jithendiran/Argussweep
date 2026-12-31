// One number that matters now, large enough to read at a glance. With `lines`, its last minutes below it.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Controls.AbstractButton {
    id: root
    objectName: "tile"
    property string value
    property string note
    property string help
    property string tone             // a dot before the name, in the colour of this part of the computer
    property string page             // opened by a click
    property string device
    property var lines: []           // as in Graph
    property string unit
    property Component body          // instead of the one number

    enabled: true
    hoverEnabled: page !== ""
    focusPolicy: page !== "" ? Qt.StrongFocus : Qt.NoFocus
    padding: Kirigami.Units.largeSpacing * 1.5
    leftPadding: padding
    rightPadding: padding
    topPadding: padding
    bottomPadding: padding
    onClicked: if (page !== "") applicationWindow().open(page)
    Accessible.role: page !== "" ? Accessible.Button : Accessible.StaticText
    Accessible.name: text + ": " + value + (note !== "" ? ", " + note : "")
    Controls.ToolTip.visible: help !== "" && pointer.hovered
    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    Controls.ToolTip.text: Session.formatter.plain(help)
    HoverHandler { id: pointer }

    background: PanelBackground {
        raised: root.page !== "" && root.hovered
        focused: root.visualFocus
    }
    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        RowLayout {
            spacing: Kirigami.Units.smallSpacing * 1.5
            Rectangle {
                visible: root.tone !== ""
                implicitWidth: 8
                implicitHeight: 8
                radius: 4
                color: Tones.of(root.tone)
            }
            SmallLabel { Layout.fillWidth: true; text: root.text }
        }
        BigValue {
            Layout.fillWidth: true
            Layout.minimumHeight: Sizes.unit * 1.9   // the same for a word, which is written smaller than a number
            visible: root.body === null
            text: root.value
        }
        Loader {
            Layout.fillWidth: true
            active: root.body !== null
            visible: active
            sourceComponent: root.body
        }
        SmallLabel {
            Layout.fillWidth: true
            visible: root.body === null
            text: root.note
        }
        Item { Layout.fillHeight: true }
        Graph {
            Layout.fillWidth: true
            Layout.preferredHeight: Sizes.unit * 2.2
            visible: root.lines.length > 0
            interactive: false
            lineWidth: 1.5
            device: root.device
            lines: root.lines
            unit: root.unit
        }
    }
}
