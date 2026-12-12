pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// The open note, in view mode.
Page {
    id: pane

    required property Workspace workspace
    required property AppConfiguration configuration
    required property bool showsBackButton
    required property bool showsRightPanelButton
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal backRequested
    signal rightPanelRequested
    // NOTE-03: phase 5 opens edit mode.
    signal editRequested
    // LINK-05
    signal folderShown
    signal failed(message: string)
    signal notified(message: string)

    // VIEW-07
    function openFind() {
        findBar.visible = true;
        findField.selectAll();
        findField.forceActiveFocus();
    }

    function closeFind() {
        findBar.visible = false;
    }

    // NAV-27
    function showLine(line: int) {
        markdown.showLine(line);
    }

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

            BarButton {
                objectName: "findButton"
                enabled: pane.workspace.notePath !== ""
                text: qsTr("Find in the note")
                icon.source: "icons/magnifying-glass.svg"
                onClicked: pane.openFind()
            }

            BarButton {
                objectName: "infoButton"
                enabled: pane.workspace.notePath !== ""
                text: qsTr("Note information")
                icon.source: "icons/info.svg"
                onClicked: infoDialog.open()
            }

            BarButton {
                objectName: "rightPanelButton"
                visible: pane.showsRightPanelButton
                text: qsTr("Right panel")
                icon.source: "icons/sidebar-simple.svg"
                onClicked: pane.rightPanelRequested()
            }

            BarButton {
                objectName: "noteMenuButton"
                enabled: pane.workspace.notePath !== ""
                text: qsTr("More")
                icon.source: "icons/dots-three-vertical.svg"
                onClicked: noteMenu.open()

                Menu {
                    id: noteMenu

                    y: parent.height

                    // D2
                    MenuItem {
                        text: qsTr("Show in Finder")
                        onTriggered: openNote.showInFolder()
                    }
                }
            }
        }
    }

    OpenNote {
        id: openNote

        workspace: pane.workspace
        onFailed: message => pane.failed(message)
    }

    NoteInfoDialog {
        id: infoDialog

        workspace: pane.workspace
        onRenameRequested: {
            renameDialog.name = openNote.editableName;
            renameDialog.open();
        }
        onDeleteRequested: deleteDialog.open()
    }

    RenameDialog {
        id: renameDialog

        objectName: "noteRenameDialog"
        onAccepted: openNote.rename(renameDialog.name)
    }

    ConfirmDialog {
        id: deleteDialog

        objectName: "noteDeleteDialog"
        title: qsTr("Delete the note")
        text: qsTr("Move %1 to the recycle bin?").arg(pane.workspace.noteTitle)
        acceptText: qsTr("Delete")
        onAccepted: openNote.moveToBin()
    }

    Shortcut {
        sequences: [StandardKey.Find]
        enabled: pane.visible && pane.workspace.notePath !== ""
        onActivated: pane.openFind()
    }

    ColumnLayout {
        anchors.fill: parent
        visible: pane.workspace.notePath !== ""
        spacing: 0

        ToolBar {
            id: findBar

            objectName: "findBar"
            visible: false
            Layout.fillWidth: true

            RowLayout {
                anchors.fill: parent
                spacing: pane.maps.spacing.margin.marginXXS

                TextField {
                    id: findField

                    objectName: "findField"
                    placeholderText: qsTr("Find in the note")
                    Layout.fillWidth: true
                    onAccepted: markdown.findNext()
                    Keys.onEscapePressed: pane.closeFind()
                }

                Label {
                    visible: findField.text !== ""
                    variant: Label.BodySmall
                    text: markdown.matchCount > 0 ? qsTr("%1 of %2").arg(markdown.currentMatch + 1).arg(markdown.matchCount) : qsTr("No match")
                    color: pane.maps.colors.text.colorTextSecondary
                }

                BarButton {
                    enabled: markdown.matchCount > 0
                    text: qsTr("Previous match")
                    icon.source: "icons/caret-up.svg"
                    onClicked: markdown.findPrevious()
                }

                BarButton {
                    objectName: "nextMatchButton"
                    enabled: markdown.matchCount > 0
                    text: qsTr("Next match")
                    icon.source: "icons/caret-down.svg"
                    onClicked: markdown.findNext()
                }

                BarButton {
                    text: qsTr("End the search")
                    icon.source: "icons/x.svg"
                    onClicked: pane.closeFind()
                }
            }
        }

        MarkdownView {
            id: markdown

            workspace: pane.workspace
            configuration: pane.configuration
            findText: findBar.visible ? findField.text : ""
            Layout.fillWidth: true
            Layout.fillHeight: true
            onEditRequested: pane.editRequested()
            onFolderShown: pane.folderShown()
            onFailed: message => pane.failed(message)
            onNotified: message => pane.notified(message)
        }
    }

    Label {
        anchors.centerIn: parent
        visible: pane.workspace.notePath === ""
        text: qsTr("No note is open")
        color: pane.maps.colors.text.colorTextSecondary
    }

    component BarButton: ToolButton {
        display: AbstractButton.IconOnly
        ToolTip.text: text
        ToolTip.visible: hovered
    }
}
