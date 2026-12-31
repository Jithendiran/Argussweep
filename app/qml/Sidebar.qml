// The list of pages. `collapsed`: only their icons.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

ColumnLayout {
    id: root

    property string current
    property bool collapsed: false
    signal opened(string name)

    spacing: 0
    readonly property real wanted: Sizes.unit * (collapsed ? 3.4 : 12.5)   // a layout sets its own implicitWidth

    component Entry: Controls.AbstractButton {
        id: entry
        property string page
        property string symbol: page
        readonly property bool chosen: page !== "" && root.current === page

        objectName: "sidebarEntry"
        Layout.fillWidth: true
        Layout.leftMargin: Kirigami.Units.largeSpacing
        Layout.rightMargin: Kirigami.Units.largeSpacing
        Layout.bottomMargin: 2
        hoverEnabled: true
        leftPadding: Kirigami.Units.largeSpacing
        rightPadding: Kirigami.Units.largeSpacing
        implicitHeight: Sizes.unit * 2
        Accessible.role: Accessible.PageTab
        Accessible.selected: chosen
        Accessible.name: text
        Controls.ToolTip.visible: root.collapsed && hovered
        Controls.ToolTip.text: text
        onClicked: root.opened(page)

        background: Rectangle {
            radius: Kirigami.Units.cornerRadius
            color: Qt.alpha(Kirigami.Theme.textColor, entry.chosen ? 0.14 : entry.hovered ? 0.06 : 0)
            border.width: entry.visualFocus ? 2 : entry.chosen ? 1 : 0
            border.color: entry.visualFocus ? Kirigami.Theme.focusColor : Qt.alpha(Kirigami.Theme.textColor, 0.15)
        }
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Icon {
                Layout.alignment: Qt.AlignVCenter | (root.collapsed ? Qt.AlignHCenter : Qt.AlignLeft)
                implicitWidth: Math.round(Sizes.unit * 1.15)
                implicitHeight: implicitWidth
                source: Hardware.iconName(entry.symbol)
            }
            PlainLabel {
                Layout.fillWidth: true
                visible: !root.collapsed
                text: entry.text
                elide: Text.ElideRight
                font.weight: entry.chosen ? Font.DemiBold : Font.Normal
            }
        }
    }
    component Line: Kirigami.Separator {
        Layout.fillWidth: true
        Layout.leftMargin: Kirigami.Units.largeSpacing
        Layout.rightMargin: Kirigami.Units.largeSpacing
        Layout.topMargin: Kirigami.Units.largeSpacing
        Layout.bottomMargin: Kirigami.Units.largeSpacing
        opacity: 0.6
    }
    // The page of one part of the computer. A computer without a battery needs none for it.
    component Part: Entry {
        required property string modelData
        readonly property var info: Hardware.pages[modelData]
        visible: info.always || chosen || info.kinds.some(kind => Session.kinds.includes(kind))
        page: modelData
        text: info.title
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.largeSpacing
        Layout.topMargin: Sizes.unit
        spacing: Kirigami.Units.largeSpacing
        Controls.ToolButton {
            objectName: "collapseSidebar"
            Layout.fillWidth: root.collapsed
            display: Controls.ToolButton.IconOnly
            // Our own sign, whatever the theme has: the same as in the menu of applications.
            contentItem: Item {
                implicitWidth: Kirigami.Units.iconSizes.medium
                implicitHeight: implicitWidth
                Image {
                    anchors.centerIn: parent
                    width: Kirigami.Units.iconSizes.medium
                    height: width
                    source: "qrc:/io.github.jithendiran.Argussweep/logo/128.png"
                    sourceSize: Qt.size(128, 128)
                    mipmap: true
                }
            }
            text: root.collapsed ? i18n("Show the names of the pages") : i18n("Show only icons")
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            Controls.ToolTip.text: text
            onClicked: Session.settings.sidebarCollapsed = !Session.settings.sidebarCollapsed
        }
        PlainLabel {
            Layout.fillWidth: true
            visible: !root.collapsed
            text: "Argussweep"
            elide: Text.ElideRight
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.2
            font.weight: Font.Bold
        }
    }

    Controls.ScrollView {
        id: view
        Layout.fillWidth: true
        Layout.fillHeight: true
        Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
        contentWidth: availableWidth

        ColumnLayout {
            width: view.availableWidth
            spacing: 0
            Entry { page: "overview"; text: i18n("Overview") }
            Entry { page: "processes"; symbol: "apps"; text: i18n("Apps and processes") }
            Entry { page: "services"; text: i18n("Services") }
            Repeater {
                model: Object.keys(Hardware.pages).filter(name => Hardware.pages[name].system)
                Part {}
            }
            Line {}
            Controls.AbstractButton {
                id: heading
                readonly property bool folded: Session.settings.hardwareFolded
                objectName: "hardwareHeading"
                visible: !root.collapsed
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                leftPadding: Kirigami.Units.largeSpacing
                hoverEnabled: true
                text: i18n("Hardware")
                Accessible.description: folded ? i18n("Folded away. Click to show.") : i18n("Click to fold away.")
                onClicked: Session.settings.hardwareFolded = !folded
                background: null
                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        implicitWidth: Kirigami.Units.iconSizes.small
                        implicitHeight: implicitWidth
                        source: "arrow-right"
                        rotation: heading.folded ? 0 : 90
                    }
                    SmallLabel { Layout.fillWidth: true; text: heading.text; font.weight: Font.DemiBold; font.underline: heading.visualFocus }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.collapsed || !heading.folded
                spacing: 0
                Repeater {
                    model: Object.keys(Hardware.pages).filter(name => !Hardware.pages[name].system)
                    Part {}
                }
                Entry { page: "connected"; text: i18n("Connected devices") }
            }
        }
    }

    Line { Layout.topMargin: 0 }
    Entry { page: "settings"; text: i18n("Settings") }
    Entry { Layout.bottomMargin: Kirigami.Units.largeSpacing; page: "about"; text: i18n("About Argussweep") }
}
