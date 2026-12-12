pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// The open note, as plain text until the viewer of phase 4.
Page {
    id: pane

    required property Workspace workspace
    required property bool showsBackButton
    readonly property MapTokens maps: Theme.maps as MapTokens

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
                display: AbstractButton.IconOnly
                text: qsTr("Back")
                icon.source: "icons/arrow-left.svg"
                onClicked: pane.backRequested()
            }

            Label {
                objectName: "noteTitle"
                variant: Label.Heading5
                elide: Label.ElideRight
                text: pane.workspace.noteTitle
                textFormat: Text.PlainText
                Layout.fillWidth: true
            }
        }
    }

    Flickable {
        anchors.fill: parent
        visible: pane.workspace.notePath !== ""
        clip: true
        contentHeight: noteText.implicitHeight
        boundsBehavior: Flickable.StopAtBounds

        Label {
            id: noteText
            objectName: "noteText"
            width: parent.width
            padding: pane.maps.spacing.padding.paddingLG
            text: pane.workspace.noteText
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }

        ScrollBar.vertical: ScrollBar {}
    }

    Label {
        anchors.centerIn: parent
        visible: pane.workspace.notePath === ""
        text: qsTr("No note is open")
        color: pane.maps.colors.text.colorTextSecondary
    }
}
