pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

ApplicationWindow {
    id: window

    readonly property bool compact: width < 600
    readonly property bool expanded: width >= 900
    readonly property bool rightPanelFixed: width >= 1200
    readonly property MapTokens maps: Theme.maps as MapTokens

    width: 1100
    height: 720
    minimumWidth: 320
    minimumHeight: 480
    visible: true
    title: qsTr("QtZettel")

    Theme.componentSize: Qt.platform.os === "android" ? ControlSize.Touch : ControlSize.Default // qmllint disable compiler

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

    // The spacing of the row shows this color as a line between two columns.
    Rectangle {
        anchors.fill: parent
        color: window.maps.colors.border.colorBorderSecondary // qmllint disable compiler
    }

    RowLayout {
        anchors.fill: parent
        spacing: window.maps.metrics.borderWidth // qmllint disable compiler

        Rectangle {
            id: sidebarColumn
            visible: window.expanded
            color: window.palette.base
            Layout.preferredWidth: 232
            Layout.fillHeight: true
        }

        NotesListPane {
            visible: !window.compact || shell.notePath === ""
            showsMenuButton: !window.expanded
            Layout.preferredWidth: 320
            Layout.fillWidth: window.compact
            Layout.fillHeight: true
            onMenuRequested: shell.sidebarOpen = true
        }

        NotePane {
            visible: !window.compact || shell.notePath !== ""
            notePath: shell.notePath
            showsBackButton: window.compact
            Layout.fillWidth: true
            Layout.fillHeight: true
            onBackRequested: shell.notePath = ""
        }

        Rectangle {
            id: rightColumn
            visible: window.rightPanelFixed
            color: window.palette.base
            Layout.preferredWidth: 280
            Layout.fillHeight: true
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
    }

    RightPanel {
        parent: window.rightPanelFixed ? rightColumn : rightDrawer.contentItem
        anchors.fill: parent
    }
}
