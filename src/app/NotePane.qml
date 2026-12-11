pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib

// The open note, with the back button that asks to close it.
Page {
    id: pane

    required property string notePath
    required property bool showsBackButton

    signal backRequested

    objectName: "notePane"

    header: ToolBar {
        contentHeight: backButton.implicitHeight

        RowLayout {
            anchors.fill: parent

            ToolButton {
                id: backButton
                objectName: "backButton"
                visible: pane.showsBackButton
                text: qsTr("Back")
                onClicked: pane.backRequested()
            }

            Label {
                objectName: "noteTitle"
                Layout.fillWidth: true
                variant: Label.Heading5
                elide: Label.ElideRight
                text: pane.notePath
                textFormat: Text.PlainText
            }
        }
    }

    Label {
        anchors.centerIn: parent
        text: pane.notePath === "" ? qsTr("No note is open") : qsTr("Note")
    }
}
