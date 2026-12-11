pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib

Item {
    objectName: "sidebar"

    Label {
        anchors.centerIn: parent
        text: qsTr("Sidebar")
    }
}
