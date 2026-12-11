pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib

Page {
    id: pane

    required property bool showsMenuButton

    signal menuRequested

    objectName: "notesList"

    header: ToolBar {
        contentHeight: menuButton.implicitHeight

        RowLayout {
            anchors.fill: parent

            ToolButton {
                id: menuButton
                objectName: "menuButton"
                visible: pane.showsMenuButton
                text: qsTr("Menu")
                onClicked: pane.menuRequested()
            }

            Label {
                variant: Label.Heading5
                elide: Label.ElideRight
                text: qsTr("Notes")
                Layout.fillWidth: true
            }
        }
    }

    Label {
        anchors.centerIn: parent
        text: qsTr("Notes list")
    }
}
