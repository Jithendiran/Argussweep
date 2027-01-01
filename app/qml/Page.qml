// The frame of every page: the banner when nothing moves, the title, "Unlock", and the content below.
// `scrolls`: the content moves as a whole. Otherwise it fills the window, and has a list with a scroll bar of its own; in
// a window lower than `leastHeight` allows, the page scrolls too, so that the list keeps some rows.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

ColumnLayout {
    id: root

    property string title
    property string subtitle
    property var topics: []        // what this page reads
    property bool scrolls: true
    property real leastHeight: 0   // of the content of a page that does not scroll as a whole
    default property alias content: column.data
    readonly property alias flickable: view.contentItem   // for tests that look at the whole page
    readonly property real inner: column.width
    readonly property real gap: Kirigami.Units.largeSpacing * 1.5

    // How many cards of at least this width fit beside each other.
    function columnsFor(width: real): int { return Math.max(1, Math.floor((column.width + gap) / (width + gap))); }

    spacing: 0

    // The page comes into view softly, and at the start of the app only with its first readings, so that one does not see
    // it being put together. A service that never answers must not leave an empty window: after a moment it shows anyway.
    property bool built: false
    property bool waited: false
    opacity: built && (waited || Session.state !== Session.Connecting) ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic } }
    property Timer patience: Timer { interval: 1500; running: true; onTriggered: root.waited = true }
    Component.onCompleted: built = true

    StatusBanner { Layout.fillWidth: true }
    RowLayout {
        Layout.fillWidth: true
        Layout.margins: Sizes.unit
        Layout.leftMargin: Sizes.unit * 1.25
        Layout.rightMargin: Sizes.unit * 1.25
        spacing: Kirigami.Units.largeSpacing
        Controls.ToolButton {
            visible: !applicationWindow().wide
            Layout.alignment: Qt.AlignTop
            icon.name: Hardware.iconName("menu")
            display: Controls.ToolButton.IconOnly
            text: i18n("Menu")
            onClicked: applicationWindow().openMenu()
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            PlainLabel {
                Layout.fillWidth: true
                text: root.title
                wrapMode: Text.Wrap   // in a narrow window on a second line rather than cut
                maximumLineCount: 2
                elide: Text.ElideRight
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.9
                font.weight: Font.Bold
                Accessible.role: Accessible.Heading
            }
            PlainLabel {
                Layout.fillWidth: true
                visible: text !== ""
                text: root.subtitle
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
            }
        }
        AccessBar { Layout.alignment: Qt.AlignTop }
    }

    Controls.ScrollView {
        id: view
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth
        Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
        ColumnLayout {
            id: column
            x: Sizes.unit * 1.25
            width: view.availableWidth - 2 * x
            height: root.scrolls ? implicitHeight : Math.max(root.leastHeight, view.availableHeight - Sizes.unit)
            spacing: root.gap
        }
        // Not from column.height: that follows the view's height, and the view's follows this one.
        contentHeight: root.scrolls ? column.implicitHeight + Sizes.unit * 1.25 : Math.max(root.leastHeight + Sizes.unit, view.availableHeight)
    }
}
