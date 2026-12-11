pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib

// The right panel, in the right column or in the right drawer.
Item {
    objectName: "rightPanel"

    Label {
        anchors.centerIn: parent
        text: qsTr("Right panel")
    }
}
