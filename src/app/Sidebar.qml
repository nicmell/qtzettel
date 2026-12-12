pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib

Item {
    id: sidebar

    signal binRequested

    objectName: "sidebar"

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Item {
            Layout.fillHeight: true
        }

        ItemDelegate {
            objectName: "binEntry"
            text: qsTr("Recycle bin")
            icon.source: "icons/trash.svg"
            Layout.fillWidth: true
            onClicked: sidebar.binRequested()
        }
    }
}
