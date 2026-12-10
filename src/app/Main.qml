pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

ApplicationWindow {
    width: 640
    height: 480
    minimumWidth: 200
    minimumHeight: 250
    visible: true
    title: qsTr("QtZettel")

    Label {
        anchors.centerIn: parent
        text: qsTr("QtZettel")
    }
}
