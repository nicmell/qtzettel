pragma ComponentBehavior: Bound

import QtQml

// The state of the shell, which each width class lays out in its own way.
QtObject {
    // The path of the open note, empty when no note is open.
    property string notePath
    // The drawers.
    property bool sidebarOpen
    property bool rightPanelOpen
}
