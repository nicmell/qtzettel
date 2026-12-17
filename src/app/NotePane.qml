pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// The open note, in view mode or in edit mode.
Page {
    id: pane

    required property Workspace workspace
    required property AppConfiguration configuration
    required property bool showsBackButton
    required property bool showsRightPanelButton
    // The open note, as the views of the pane and the right panel show it.
    readonly property NoteSession session: noteSession
    readonly property MapTokens maps: Theme.maps as MapTokens
    // The first line of the editor when edit mode opened.
    property int editorLine: -1
    // EDIT-14
    readonly property alias focusMode: editor.focusMode
    readonly property bool narrow: pane.Window.width < 600

    signal backRequested
    signal rightPanelRequested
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

    // The next match in the mode that shows, or the one before it.
    function findNext(backward: bool) {
        if (editor.active)
            editor.findNext(findField.text, regexSwitch.checked, backward);
        else if (backward)
            markdown.findPrevious();
        else
            markdown.findNext();
    }

    function closeFind() {
        findBar.visible = false;
    }

    // NAV-27
    function showLine(line: int) {
        if (editor.active)
            editor.showLine(line);
        else
            markdown.showLine(line);
    }

    // NOTE-02 and NOTE-03: a switch of mode keeps the first visible source
    // line. With no scroll in edit mode, view mode comes back to its place.
    function setEditing(editing: bool) {
        if (editing === editor.active)
            return;
        if (editing) {
            markdown.keepPlace();
            pane.closeFind();
            editor.active = true;
            editor.showLine(markdown.keptLine);
            pane.editorLine = editor.topLine();
        } else {
            const line = editor.topLine();
            editor.active = false;
            if (line !== pane.editorLine) {
                markdown.keptLine = line;
                markdown.keptOffset = 0;
            }
            markdown.showKeptPlace();
        }
    }

    // EDIT-04
    function leave() {
        editor.leave();
    }

    objectName: "notePane"

    header: ToolBar {
        visible: !pane.focusMode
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
                text: pane.workspace.documentTitle
                textFormat: Text.PlainText
                Layout.fillWidth: true
            }

            Label {
                objectName: "saveState"
                visible: editor.active
                variant: Label.BodySmall
                text: editor.saveState
                color: pane.maps.colors.text.colorTextSecondary
            }

            // NOTE-02
            BarButton {
                objectName: "editButton"
                enabled: pane.workspace.documentPath !== ""
                text: editor.active ? qsTr("View mode") : qsTr("Edit mode")
                icon.source: editor.active ? "icons/eye.svg" : "icons/pencil-simple.svg"
                onClicked: pane.setEditing(!editor.active)
            }

            // Edit mode has its own find, in the toolbar of the editor.
            BarButton {
                objectName: "findButton"
                visible: !editor.active && !pane.narrow
                enabled: pane.workspace.documentPath !== ""
                text: qsTr("Find in the note")
                icon.source: "icons/magnifying-glass.svg"
                onClicked: pane.openFind()
            }

            BarButton {
                objectName: "infoButton"
                visible: !pane.narrow
                enabled: pane.workspace.documentPath !== ""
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
                enabled: pane.workspace.documentPath !== ""
                text: qsTr("More")
                icon.source: "icons/dots-three-vertical.svg"
                onClicked: noteMenu.open()

                Menu {
                    id: noteMenu

                    y: parent.height

                    MenuItem {
                        objectName: "findMenuItem"
                        visible: pane.narrow && !editor.active
                        height: visible ? implicitHeight : 0
                        text: qsTr("Find in the note")
                        onTriggered: pane.openFind()
                    }

                    MenuItem {
                        objectName: "infoMenuItem"
                        visible: pane.narrow
                        height: visible ? implicitHeight : 0
                        text: qsTr("Note information")
                        onTriggered: infoDialog.open()
                    }

                    // D2
                    MenuItem {
                        text: qsTr("Show in Finder")
                        onTriggered: openNote.showInFolder()
                    }
                }
            }
        }
    }

    NoteSession {
        id: noteSession

        workspace: pane.workspace
    }

    OpenNote {
        id: openNote

        session: noteSession
        onFailed: message => pane.failed(message)
    }

    NoteInfoDialog {
        id: infoDialog

        workspace: pane.workspace
        session: noteSession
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
        text: qsTr("Move %1 to the recycle bin?").arg(pane.workspace.documentTitle)
        acceptText: qsTr("Delete")
        onAccepted: openNote.moveToBin()
    }

    Shortcut {
        sequences: [StandardKey.Find]
        enabled: pane.visible && pane.workspace.documentPath !== "" && !editor.active
        onActivated: pane.openFind()
    }

    ColumnLayout {
        anchors.fill: parent
        visible: pane.workspace.documentPath !== ""
        spacing: 0

        ToolBar {
            id: findBar

            objectName: "findBar"
            visible: false
            Layout.fillWidth: true

            ColumnLayout {
                anchors.fill: parent
                spacing: pane.maps.spacing.margin.marginXXS

                RowLayout {
                    spacing: pane.maps.spacing.margin.marginXXS
                    Layout.fillWidth: true

                    TextField {
                        id: findField

                        objectName: "findField"
                        placeholderText: qsTr("Find in the note")
                        Layout.fillWidth: true
                        onAccepted: pane.findNext(false)
                        Keys.onEscapePressed: pane.closeFind()
                    }

                    Label {
                        visible: findField.text !== "" && !editor.active
                        variant: Label.BodySmall
                        text: markdown.matchCount > 0 ? qsTr("%1 of %2").arg(markdown.currentMatch + 1).arg(markdown.matchCount) : qsTr("No match")
                        color: pane.maps.colors.text.colorTextSecondary
                    }

                    BarButton {
                        enabled: editor.active ? findField.text !== "" : markdown.matchCount > 0
                        text: qsTr("Previous match")
                        icon.source: "icons/caret-up.svg"
                        onClicked: pane.findNext(true)
                    }

                    BarButton {
                        objectName: "nextMatchButton"
                        enabled: editor.active ? findField.text !== "" : markdown.matchCount > 0
                        text: qsTr("Next match")
                        icon.source: "icons/caret-down.svg"
                        onClicked: pane.findNext(false)
                    }

                    BarButton {
                        text: qsTr("End the search")
                        icon.source: "icons/x.svg"
                        onClicked: pane.closeFind()
                    }
                }

                // The replace of edit mode, with regular expressions and an
                // empty replacement.
                GridLayout {
                    id: replaceGrid

                    readonly property bool narrow: findBar.width < 600

                    visible: editor.active
                    columns: replaceGrid.narrow ? 2 : 4
                    columnSpacing: pane.maps.spacing.margin.marginXXS
                    rowSpacing: pane.maps.spacing.margin.marginXXS
                    Layout.fillWidth: true

                    TextField {
                        id: replaceField

                        objectName: "replaceField"
                        placeholderText: qsTr("Replace with")
                        Layout.fillWidth: true
                        Layout.columnSpan: replaceGrid.narrow ? 2 : 1
                        Keys.onEscapePressed: pane.closeFind()
                    }

                    Switch {
                        id: regexSwitch

                        objectName: "regexSwitch"
                        text: qsTr("Regular expression")
                        Layout.columnSpan: replaceGrid.narrow ? 2 : 1
                    }

                    Button {
                        objectName: "replaceButton"
                        enabled: findField.text !== ""
                        text: qsTr("Replace")
                        Layout.fillWidth: replaceGrid.narrow
                        Layout.preferredWidth: replaceGrid.narrow ? 1 : -1
                        onClicked: editor.replace(findField.text, replaceField.text, regexSwitch.checked)
                    }

                    Button {
                        objectName: "replaceAllButton"
                        enabled: findField.text !== ""
                        text: qsTr("Replace all")
                        Layout.fillWidth: replaceGrid.narrow
                        Layout.preferredWidth: replaceGrid.narrow ? 1 : -1
                        onClicked: editor.replaceAll(findField.text, replaceField.text, regexSwitch.checked)
                    }
                }
            }
        }

        StackLayout {
            currentIndex: editor.active ? 1 : 0
            Layout.fillWidth: true
            Layout.fillHeight: true

            MarkdownView {
                id: markdown

                session: noteSession
                configuration: pane.configuration
                findText: findBar.visible && !editor.active ? findField.text : ""
                onEditRequested: pane.setEditing(true)
                onFolderShown: pane.folderShown()
                onFailed: message => pane.failed(message)
                onNotified: message => pane.notified(message)
            }

            NoteEditor {
                id: editor

                workspace: pane.workspace
                session: noteSession
                configuration: pane.configuration
                onFailed: message => pane.failed(message)
                onNotified: message => pane.notified(message)
                onFindRequested: pane.openFind()
            }
        }
    }

    Label {
        anchors.centerIn: parent
        visible: pane.workspace.documentPath === ""
        text: qsTr("No note is open")
        color: pane.maps.colors.text.colorTextSecondary
    }

    component BarButton: ToolButton {
        display: AbstractButton.IconOnly
        ToolTip.text: text
        ToolTip.visible: hovered
    }
}
