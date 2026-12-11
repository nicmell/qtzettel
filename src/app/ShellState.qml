pragma ComponentBehavior: Bound

import QtQml

QtObject {
    // The path of the open note, empty when no note is open.
    property string notePath
    // The drawers.
    property bool sidebarOpen
    property bool rightPanelOpen
}
