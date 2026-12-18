pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

ApplicationWindow {
    id: window

    required property Workspace workspace
    required property AppConfiguration configuration
    required property FormatViews formats
    required property SyncController sync
    required property GitHubController github
    readonly property bool compact: width < 600
    readonly property bool expanded: width >= 900
    readonly property bool rightPanelFixed: width >= 1200
    readonly property MapTokens maps: Theme.maps as MapTokens

    function report(message: string) {
        toast.text = message;
        toast.open();
    }

    function notify(message: string) {
        notice.text = message;
        notice.open();
    }

    function showNotes() {
        shell.sidebarOpen = false;
        if (pages.depth > 1)
            pages.pop(null, StackView.Immediate);
    }

    function showPage(page: Component) {
        window.showNotes();
        pages.push(page);
    }

    // NFR-11: the Back key of Android, after the popups.
    function goBack() {
        if (pages.depth > 1)
            pages.pop();
        else if (window.compact && window.workspace.documentPath !== "")
            window.workspace.documentPath = "";
        else
            window.workspace.folder = window.workspace.folder.split("/").slice(0, -1).join("/");
    }

    // A page of a format.
    function pushFormatPage(source: url) {
        pages.push(formatPage, {
            pageSource: source
        });
    }

    width: 1100
    height: 720
    minimumWidth: 320
    minimumHeight: 480
    visible: true
    title: qsTr("QtZettel")

    Theme.componentSize: Qt.platform.os === "android" ? ControlSize.Touch : ControlSize.Default // qmllint disable compiler

    // EDIT-04
    onClosing: documentPane.leave()
    onExpandedChanged: {
        if (window.expanded)
            shell.sidebarOpen = false;
    }
    onRightPanelFixedChanged: {
        if (window.rightPanelFixed)
            shell.rightPanelOpen = false;
    }

    ShellState {
        id: shell
        objectName: "shell"
    }

    BackKey {
        overlay: window.Overlay.overlay
        active: pages.depth > 1 || (window.compact && window.workspace.documentPath !== "") || window.workspace.folder !== ""
        onActivated: window.goBack()
    }

    Connections {
        target: window.workspace

        function onFailed(message: string) {
            window.report(message);
        }

        function onNotified(message: string) {
            window.notify(message);
        }

        // NFR-11: under 600 px the list hides, and the view takes the keys.
        function onDocumentPathChanged() {
            if (window.compact && window.workspace.documentPath !== "")
                documentPane.takeFocus();
        }

        // LINK-05: under 600 px the list shows only with no note open.
        function onFolderChanged() {
            if (window.compact)
                window.workspace.documentPath = "";
        }
    }

    // The spacing of the row shows this color as a line between two columns.
    Rectangle {
        anchors.fill: parent
        color: window.maps.colors.border.colorBorderSecondary
    }

    RowLayout {
        anchors.fill: parent
        spacing: window.maps.metrics.borderWidth

        Rectangle {
            id: sidebarColumn
            visible: window.expanded && !documentPane.coversWindow
            color: window.palette.base
            Layout.preferredWidth: 232
            Layout.fillHeight: true
        }

        // The pages of the sidebar go over the panes of the notes.
        StackView {
            id: pages
            objectName: "pages"
            initialItem: notesPanes
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }

    RowLayout {
        id: notesPanes
        spacing: window.maps.metrics.borderWidth

        NotesListPane {
            id: notesPane

            visible: (!window.compact || window.workspace.documentPath === "") && !documentPane.coversWindow
            workspace: window.workspace
            configuration: window.configuration
            formats: window.formats
            showsMenuButton: !window.expanded
            Layout.preferredWidth: 320
            Layout.fillWidth: window.compact
            Layout.fillHeight: true
            onMenuRequested: shell.sidebarOpen = true
            onDocumentEntered: documentPane.takeFocus()
            onFailed: message => window.report(message)
            onNotified: message => window.notify(message)
            onSearchShown: {
                window.showNotes();
                shell.rightPanelOpen = false;
                // LINK-05: under 600 px the list shows only with no note open.
                if (window.compact)
                    window.workspace.documentPath = "";
            }
        }

        DocumentPane {
            id: documentPane

            visible: !window.compact || window.workspace.documentPath !== ""
            workspace: window.workspace
            configuration: window.configuration
            formats: window.formats
            showsBackButton: window.compact
            showsRightPanelButton: !window.rightPanelFixed
            Layout.fillWidth: true
            Layout.fillHeight: true
            onBackRequested: window.workspace.documentPath = ""
            // NFR-11: under 600 px the list shows again, and takes the keys.
            onVisibleChanged: {
                if (!documentPane.visible)
                    notesPane.takeFocus();
            }
            onFailed: message => window.report(message)
            onNotified: message => window.notify(message)
            onRightPanelRequested: shell.rightPanelOpen = true
            // LINK-05: under 600 px the list shows only with no note open.
            onFolderShown: {
                if (window.compact)
                    window.workspace.documentPath = "";
            }
        }

        Rectangle {
            id: rightColumn
            visible: window.rightPanelFixed && !documentPane.coversWindow && documentPane.panels.length > 0
            color: window.palette.base
            Layout.preferredWidth: 280
            Layout.fillHeight: true
        }
    }

    Component {
        id: binPage

        RecycleBinPage {
            workspace: window.workspace
            onCloseRequested: pages.pop()
            onFailed: message => window.report(message)
        }
    }

    Component {
        id: repositoriesPage

        RepositoriesPage {
            workspace: window.workspace
            onCloseRequested: pages.pop()
            onFormRequested: id => pages.push(repositoryForm, {
                    repositoryId: id
                })
            onFailed: message => window.report(message)
        }
    }

    Component {
        id: repositoryForm

        RepositoryForm {
            workspace: window.workspace
            onCloseRequested: pages.pop()
            onCloneRequested: title => {
                cloneDialog.repositoryTitle = title;
                cloneDialog.open();
            }
            onGitHubRequested: gitHubPicker.open()
        }
    }

    Component {
        id: syncPage

        SyncPage {
            sync: window.sync
            github: window.github
            repositoryTitle: window.workspace.repositoryTitle
            onCloseRequested: pages.pop()
            onLogRequested: pages.push(syncLogPage)
            onGitHubRequested: pages.push(gitHubAccountPage)
        }
    }

    Component {
        id: syncLogPage

        SyncLogPage {
            sync: window.sync
            onCloseRequested: pages.pop()
        }
    }

    Connections {
        target: window.sync

        function onFailed(message: string) {
            window.report(message);
        }

        function onStopped() {
            syncStoppedDialog.open();
        }

        function onCloned() {
            window.showNotes();
        }

        // After the handlers of the answer before it.
        function onHostKeyAsked() {
            Qt.callLater(hostKeyDialog.showQuestion);
        }
    }

    HostKeyDialog {
        id: hostKeyDialog

        sync: window.sync
    }

    CloneDialog {
        id: cloneDialog

        sync: window.sync
        github: window.github
        onGitHubCloneFailed: message => window.report(message)
    }

    GitHubRepositoryPicker {
        id: gitHubPicker

        github: window.github
        onSignInRequested: window.showPage(gitHubAccountPage)
    }

    Component {
        id: gitHubAccountPage

        GitHubAccountPage {
            github: window.github
            onCloseRequested: pages.pop()
        }
    }

    Connections {
        target: window.github

        function onFailed(message: string) {
            window.report(message);
        }

        function onPublished() {
            window.notify(qsTr("Published to GitHub"));
        }
    }

    SyncStoppedDialog {
        id: syncStoppedDialog

        sync: window.sync
        onLogRequested: window.showPage(syncLogPage)
        onResetRequested: stoppedResetDialog.ask()
    }

    ResetDialog {
        id: stoppedResetDialog

        sync: window.sync
    }

    Component {
        id: configurationPage

        ConfigurationPage {
            workspace: window.workspace
            configuration: window.configuration
            formats: window.formats
            onCloseRequested: pages.pop()
            onPageRequested: source => window.pushFormatPage(source)
            onGitHubRequested: pages.push(gitHubAccountPage)
            onKeysRequested: pages.push(keyManagerPage)
        }
    }

    Component {
        id: formatPage

        Loader {
            id: formatPageLoader

            required property url pageSource
            readonly property FormatPage page: formatPageLoader.status === Loader.Ready ? formatPageLoader.item as FormatPage : null

            Component.onCompleted: formatPageLoader.setSource(formatPageLoader.pageSource, {
                workspace: window.workspace
            })

            Connections {
                target: formatPageLoader.page

                function onCloseRequested() {
                    pages.pop();
                }

                function onFailed(message: string) {
                    window.report(message);
                }
            }
        }
    }

    Component {
        id: keyManagerPage

        KeyManagerPage {
            keys: window.sync.keys
            onCloseRequested: pages.pop()
            onFailed: message => window.report(message)
        }
    }

    Drawer {
        id: sidebarDrawer
        objectName: "sidebarDrawer"
        padding: 0
        interactive: !window.expanded
        visible: shell.sidebarOpen
        onOpened: shell.sidebarOpen = true
        onClosed: shell.sidebarOpen = false
    }

    Drawer {
        id: rightDrawer
        objectName: "rightDrawer"
        edge: Qt.RightEdge
        padding: 0
        interactive: !window.rightPanelFixed
        visible: shell.rightPanelOpen
        onOpened: shell.rightPanelOpen = true
        onClosed: shell.rightPanelOpen = false
    }

    Sidebar {
        parent: window.expanded ? sidebarColumn : sidebarDrawer.contentItem
        anchors.fill: parent
        workspace: window.workspace
        configuration: window.configuration
        sync: window.sync
        onRepositoriesRequested: window.showPage(repositoriesPage)
        onSettingsRequested: window.showPage(configurationPage)
        onBinRequested: window.showPage(binPage)
        onSyncRequested: window.showPage(syncPage)
        onNavigated: window.showNotes()
        onFailed: message => window.report(message)
    }

    RightPanel {
        parent: window.rightPanelFixed ? rightColumn : rightDrawer.contentItem
        anchors.fill: parent
        workspace: window.workspace
        view: documentPane.view
        panels: documentPane.panels
        onPlaceRequested: place => {
            documentPane.showPlace(place);
            shell.rightPanelOpen = false;
        }
        onNavigated: shell.rightPanelOpen = false
        onFailed: message => window.report(message)
    }

    Toast {
        id: toast
        objectName: "toast"
        status: Toast.Error
    }

    Toast {
        id: notice
        objectName: "notice"
    }
}
