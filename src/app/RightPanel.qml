pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib

Item {
    objectName: "rightPanel"

    Label {
        anchors.centerIn: parent
        text: qsTr("Right panel")
    }
}
