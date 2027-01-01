// The services of the computer and of the user.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Page {
    id: root
    title: i18n("Services")
    subtitle: i18n("Programs that run in the background, for the computer or for you.")
    topics: ["services"]
    scrolls: false
    leastHeight: Sizes.unit * 18

    readonly property real cellWidth: Math.min(Sizes.unit * 6.5, Math.max(Sizes.unit * 4.25, inner * 0.27))
    readonly property bool narrow: inner < Sizes.unit * 34   // then the owner has no column of its own

    ServiceModel { id: services }

    component SortHeader: ColumnHeader {
        required property int sorts
        Layout.preferredWidth: root.cellWidth
        active: services.sortColumn === sorts
        descending: services.descending
        onClicked: services.sortBy(sorts)
    }

    Panel {
        Layout.fillWidth: true
        Layout.fillHeight: true
        inset: Kirigami.Units.largeSpacing * 1.5
        contentItem: ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            GridLayout {
                Layout.fillWidth: true
                columns: root.narrow ? 1 : 2
                columnSpacing: Kirigami.Units.largeSpacing
                rowSpacing: Kirigami.Units.largeSpacing
                Flow {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    component Choice: Pill {
                        required property int show
                        objectName: "serviceFilter"
                        checked: services.show === show
                        onClicked: services.show = show
                    }
                    Choice { show: ServiceModel.Running; text: i18nc("services that run, and how many", "Running %1", services.runningCount) }
                    Choice {
                        visible: services.pausedCount > 0 || services.show === show
                        show: ServiceModel.Paused
                        text: i18nc("services that are paused, and how many", "Paused %1", services.pausedCount)
                    }
                    Choice { show: ServiceModel.Failed; text: i18nc("services that failed, and how many", "Failed %1", services.failedCount) }
                    Choice { show: ServiceModel.Everything; text: i18nc("all services, and how many", "All %1", services.allCount) }
                }
                PageSearch {
                    objectName: "serviceSearch"
                    Layout.fillWidth: root.narrow
                    Layout.preferredWidth: Sizes.unit * 13
                    placeholderText: i18n("Name or description")
                    results: list
                    busy: menu.shown || applicationWindow().dialogOpen
                    shown: services.search
                    onEdited: words => services.search = words
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.rightMargin: Sizes.unit
                spacing: 0
                SortHeader { text: i18n("Name"); help: i18n("The service, and what it is for."); sorts: ServiceModel.ByName; alignLeft: true; Layout.fillWidth: true }
                SortHeader { text: i18n("State"); help: i18n("Running, stopped, paused or failed."); sorts: ServiceModel.ByState; alignLeft: true }
                SortHeader { visible: !root.narrow; text: i18n("Belongs to"); help: i18n("The computer, or only you."); sorts: ServiceModel.ByOwner; alignLeft: true }
                SortHeader { text: i18n("Memory"); help: i18n("Memory of all its processes, with the files it keeps in memory."); sorts: ServiceModel.ByMemory }
            }
            ListView {
                id: list
                objectName: "serviceList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                model: services
                clip: true
                reuseItems: true
                activeFocusOnTab: true
                keyNavigationEnabled: true
                boundsBehavior: Flickable.StopAtBounds
                Accessible.role: Accessible.Table
                Accessible.name: root.title
                Controls.ScrollBar.vertical: Controls.ScrollBar {}
                delegate: Controls.AbstractButton {
                    id: row
                    objectName: "serviceRow"
                    required property string serviceId
                    required property string name
                    required property string title  // the name without ".service"
                    required property string scope
                    required property string state
                    required property string description
                    required property string memory
                    required property bool running
                    required property bool failed
                    required property bool paused
                    readonly property bool chosen: applicationWindow().inspectedService === serviceId
                    width: ListView.view.width - Sizes.unit
                    hoverEnabled: true
                    leftPadding: Kirigami.Units.smallSpacing * 2
                    rightPadding: 0
                    topPadding: Kirigami.Units.smallSpacing * 1.5
                    bottomPadding: topPadding
                    Accessible.name: title + ", " + state
                    Keys.onMenuPressed: menu.openFor(row, row)
                    onClicked: applicationWindow().inspectService(serviceId, name, title)
                    background: Rectangle {
                        radius: Kirigami.Units.cornerRadius
                        color: Qt.alpha(Kirigami.Theme.textColor, row.chosen ? 0.13 : row.hovered || row.visualFocus ? 0.06 : 0)
                    }
                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: menu.openFor(row, null)
                    }
                    contentItem: RowLayout {
                        spacing: 0
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            PlainLabel { Layout.fillWidth: true; text: row.title; elide: Text.ElideMiddle }
                            SmallLabel { Layout.fillWidth: true; text: row.description }
                        }
                        Item {
                            Layout.preferredWidth: root.cellWidth
                            implicitHeight: badge.implicitHeight
                            PlainLabel {
                                id: badge
                                readonly property color tone: row.failed ? Kirigami.Theme.negativeTextColor : row.paused ? Kirigami.Theme.neutralTextColor
                                                              : row.running ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.disabledTextColor
                                width: Math.min(implicitWidth, parent.width)
                                leftPadding: Kirigami.Units.largeSpacing
                                rightPadding: Kirigami.Units.largeSpacing
                                topPadding: 2
                                bottomPadding: 2
                                text: row.state
                                elide: Text.ElideRight
                                font: Kirigami.Theme.smallFont
                                color: tone
                                background: Rectangle { radius: height / 2; color: Qt.alpha(badge.tone, 0.15) }
                            }
                        }
                        PlainLabel {
                            visible: !root.narrow
                            Layout.preferredWidth: root.cellWidth
                            leftPadding: Kirigami.Units.smallSpacing * 2
                            text: Hardware.ownerName(row.scope)
                            elide: Text.ElideRight
                        }
                        PlainLabel {
                            Layout.preferredWidth: root.cellWidth
                            rightPadding: Kirigami.Units.smallSpacing * 2
                            horizontalAlignment: Text.AlignRight
                            text: row.memory
                            font.features: {"tnum": 1}
                        }
                    }
                }
                Kirigami.LoadingPlaceholder {
                    objectName: "servicesLoading"
                    anchors.centerIn: parent
                    visible: list.count === 0 && services.loading && Session.state !== Session.Unavailable
                }
                Kirigami.PlaceholderMessage {
                    objectName: "servicesEmpty"
                    anchors.centerIn: parent
                    width: parent.width - Sizes.unit * 4
                    visible: list.count === 0 && !services.loading && Session.state === Session.Live
                    text: services.unavailable ? i18n("Could not read services")
                         : services.show === ServiceModel.Failed && services.search.trim() === "" ? i18n("No service has failed") : i18n("No service matches")
                }
            }
            SmallLabel {
                Layout.fillWidth: true
                visible: !services.loading && !services.unavailable
                text: i18np("%1 service", "%1 services", list.count)
            }
        }
    }

    DesktopMenu {
        id: menu
        property var service: ({running: false, paused: false})
        // The values are taken now: the row may show another service while the menu is open.
        function openFor(row: var, button: Item): void {
            service = {id: row.serviceId, name: row.name, title: row.title, scope: row.scope, running: row.running, paused: row.paused};
            open(button);
        }
        // Does "start", "stop", "restart" or "continue" to the service of the menu; the window asks first where needed.
        function change(verb: string): void { applicationWindow().changeService(service.name, service.scope, verb); }
        MenuEntry { text: i18n("Details"); iconName: "documentinfo"; onTriggered: applicationWindow().inspectService(menu.service.id, menu.service.name, menu.service.title) }
        MenuEntry { separator: true }
        MenuEntry { text: i18n("Start"); iconName: "media-playback-start"; visible: !menu.service.running && !menu.service.paused; onTriggered: menu.change("start") }
        MenuEntry { text: i18n("Continue"); iconName: "media-playback-start"; visible: menu.service.paused ?? false; onTriggered: menu.change("continue") }
        MenuEntry { text: i18n("Restart…"); iconName: "view-refresh"; visible: menu.service.running && !menu.service.paused; onTriggered: menu.change("restart") }
        MenuEntry { text: i18n("Stop…"); iconName: "media-playback-stop"; visible: menu.service.running && !menu.service.paused; onTriggered: menu.change("stop") }
    }
}
