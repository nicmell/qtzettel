pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib

// The notes list, with the menu button that asks for the sidebar.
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
                Layout.fillWidth: true
                variant: Label.Heading5
                elide: Label.ElideRight
                text: qsTr("Notes")
            }
        }
    }

    Label {
        anchors.centerIn: parent
        text: qsTr("Notes list")
    }
}
