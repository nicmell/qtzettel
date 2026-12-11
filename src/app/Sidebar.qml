pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib

// The sidebar, in the left column or in the left drawer.
Item {
    objectName: "sidebar"

    Label {
        anchors.centerIn: parent
        text: qsTr("Sidebar")
    }
}
