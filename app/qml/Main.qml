// The window: the list of pages, the open page, and the details of one thing beside it. Only one page exists at a time.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Kirigami.AbstractApplicationWindow {
    id: root

    property string startPage: "overview"
    property string currentPage: ""
    readonly property Item pageItem: pages.item
    // From here on the list of pages is always there; below, a button opens it.
    readonly property bool wide: width > Sizes.unit * 48
    // The details stand beside the page, or in its place when there is no room for both.
    readonly property bool roomForBoth: width - (wide ? sidebar.width : 0) > Sizes.unit * 50
    readonly property bool dialogOpen: forceQuit.visible || serviceQuestion.visible || unlockHelp.visible || about.visible

    // What the details are about, for the tables to mark its row.
    readonly property var inspectedProcess: inspector.kind === "Process" ? inspector.item?.process ?? null : null
    readonly property string inspectedDevice: inspector.kind === "Device" ? inspector.item?.deviceId ?? "" : ""
    readonly property string inspectedService: inspector.kind === "Service" ? inspector.item?.serviceId ?? "" : ""

    title: pageItem?.title ?? ""
    width: Sizes.unit * 70
    height: Sizes.unit * 45
    minimumWidth: Sizes.unit * 20
    minimumHeight: Sizes.unit * 22

    readonly property var otherPages: ({overview: "OverviewPage", processes: "ProcessesPage", services: "ServicesPage", connected: "ConnectedPage",
                                        settings: "SettingsPage"})
    // Opens a page by its name. `options`: properties of the page, such as {tab: 1} or {device: "disk:sda"}.
    // "about" is a popup over the page that is there.
    function open(name: string, options: var): void {
        menu.close();
        if (name === "about") {
            if (currentPage === "") {
                open("overview", {});
                aboutAtStart.start();   // the window has no size yet to stand in the middle of
            } else {
                about.open();
            }
            return;
        }
        about.close();
        if (name === "usb")
            name = "connected";
        if (!(name in otherPages) && !(name in Hardware.pages))
            name = "overview";
        if (name === currentPage) {
            Object.assign(pages.item, options ?? {});
            return;
        }
        closeInspector();
        currentPage = name;
        pages.setSource(name in otherPages ? otherPages[name] + ".qml" : "DevicePage.qml",
                        Object.assign(name in otherPages ? {} : {topic: name}, options ?? {}));
    }
    // The menu of the whole app, at the pointer.
    function openMenu(): void { menu.open(); }

    // The details of a process {pid, start, name, ...}, a device, a service, or the health of a drive.
    function inspectProcess(process: var): void { inspector.show("Process", process); }
    // Opens the panel at the side for a device.
    function inspectDevice(id: string): void { inspector.show("Device", {id: id}); }
    // Opens the panel at the side for a service. `name` is systemd's, `title` is for people.
    function inspectService(id: string, name: string, title: string): void { inspector.show("Service", {id: id, name: name, title: title}); }
    // Opens the panel at the side with the health of a drive ("nvme0n1").
    function inspectDrive(disk: string, name: string): void { inspector.show("Drive", {disk: disk, name: name}); }
    // Closes the panel at the side.
    function closeInspector(): void { inspector.kind = ""; }

    // Stopping the wrong service can end the desktop session, so that is always confirmed.
    function changeService(name: string, scope: string, verb: string): void {
        if (verb === "stop" || verb === "restart")
            serviceQuestion.ask(name, scope, verb);
        else
            Session.serviceActions.run(name, scope, verb);
    }

    Component.onCompleted: open(startPage)

    // The lists of the open page are read while it can be seen; the hardware all the time (session.cpp).
    Binding {
        target: Session
        property: "topics"
        value: root.pageItem?.topics ?? []
    }
    Binding {
        target: Session
        property: "windowVisible"
        value: root.visible && root.visibility !== Window.Minimized
    }

    component Pages: Sidebar {
        current: root.currentPage
        onOpened: name => root.open(name)
    }
    component Side: Rectangle {
        color: Kirigami.ColorUtils.tintWithAlpha(Tones.palette.window, Tones.palette.windowText, 0.03)
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Side {
            id: sidebar
            visible: root.wide
            Layout.fillHeight: true
            implicitWidth: fixedPages.wanted
            Pages {
                id: fixedPages
                anchors.fill: parent
                collapsed: Session.settings.sidebarCollapsed
            }
        }
        Kirigami.Separator { visible: root.wide; Layout.fillHeight: true }
        Loader {
            id: pages
            objectName: "pages"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !details.visible || root.roomForBoth
        }
        Kirigami.Separator { visible: details.visible && root.roomForBoth; Layout.fillHeight: true }
        Side {
            id: details
            visible: inspector.active
            Layout.fillHeight: true
            Layout.fillWidth: !root.roomForBoth
            Layout.preferredWidth: root.roomForBoth ? Sizes.unit * 22 : -1
            Loader {
                id: inspector
                objectName: "inspector"
                property string kind: ""   // Process, Device, Service or Drive
                anchors.fill: parent
                active: kind !== ""
                // The same panel stays for the next process: it keeps what is folded and where it was scrolled to.
                function show(what: string, subject: var): void {
                    if (kind !== what) {
                        kind = "";
                        setSource(what + "Panel.qml");
                        kind = what;
                    }
                    item.show(subject);
                }
                Connections {
                    target: inspector.item
                    function onDismissed() { root.closeInspector(); }
                }
            }
        }
    }

    Controls.Drawer {
        id: menu
        objectName: "menu"
        edge: Qt.application.layoutDirection === Qt.RightToLeft ? Qt.RightEdge : Qt.LeftEdge
        height: root.height
        width: Sizes.unit * 14
        leftPadding: 0
        rightPadding: 0
        topPadding: 0
        bottomPadding: 0
        interactive: !root.wide
        contentItem: Loader {
            active: menu.visible
            sourceComponent: Pages {}
        }
    }
    onWideChanged: if (wide) menu.close()

    // Messages are shown by the desktop itself. A click on "Force quit…" there comes back here, to the question below.
    Connections {
        target: Session.notifier
        function onForceQuitWanted(name, keys) {
            root.show();
            root.raise();
            root.requestActivate();
            forceQuit.ask(name, keys);
        }
    }

    Connections {
        target: Session.admin
        function onHelperMissing() { unlockHelp.open(); }
        function onRefused(reason) { root.showPassiveNotification(reason, "long"); }   // the answer belongs where the click was
    }
    UnlockHelp { id: unlockHelp }
    AboutDialog { id: about }
    Timer { id: aboutAtStart; interval: 500; onTriggered: about.open() }

    // One dialog for the whole app: ending a program without saving is always confirmed.
    property alias forceQuitDialog: forceQuit
    AppDialog {
        id: forceQuit
        property string name
        property var keys: []
        // Asks about these processes of `program`. Nothing happens before the user agrees.
        function ask(program: string, processes: var): void {
            name = program;
            keys = processes;
            open();
        }
        title: i18n("Force quit %1?", Session.formatter.plain(name))
        subtitle: keys.length > 1 ? i18np("%1 process ends at once. Unsaved work is lost.", "%1 processes end at once. Unsaved work is lost.", keys.length)
                                  : i18n("It ends at once. Unsaved work is lost.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18n("Force quit")
            icon.name: "process-stop"
            onTriggered: {
                Session.processActions.run(forceQuit.name, forceQuit.keys, "force-quit");
                forceQuit.close();
            }
        }
    }
    property alias serviceDialog: serviceQuestion
    AppDialog {
        id: serviceQuestion
        property string name
        property string scope
        property string verb
        readonly property bool stops: verb === "stop"
        readonly property string called: Session.formatter.plain(name.replace(/\.service$/, ""))   // as the list names it
        // Asks before `what` ("stop" or "restart") is done to a service of `owner` ("system" or "user").
        function ask(service: string, owner: string, what: string): void {
            name = service;
            scope = owner;
            verb = what;
            open();
        }
        title: stops ? i18n("Stop %1?", called) : i18n("Restart %1?", called)
        subtitle: stops ? i18n("Programs that need this service may stop working. Stopping parts of the desktop can sign you out.")
                        : i18n("Programs that use this service may be interrupted while it restarts.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: serviceQuestion.stops ? i18n("Stop") : i18n("Restart")
            icon.name: serviceQuestion.stops ? "media-playback-stop" : "view-refresh"
            onTriggered: {
                Session.serviceActions.run(serviceQuestion.name, serviceQuestion.scope, serviceQuestion.verb);
                serviceQuestion.close();
            }
        }
    }
}
