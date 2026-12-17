pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// The open note, in view mode or in edit mode.
DocumentView {
    id: noteView

    // The open note, as the views and the panels show it.
    final readonly property NoteSession session: noteSession
    readonly property MapTokens maps: Theme.maps as MapTokens
    // The first line of the editor when edit mode opened.
    property int editorLine: -1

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
            noteView.closeFind();
            editor.active = true;
            editor.showLine(markdown.keptLine);
            noteView.editorLine = editor.topLine();
        } else {
            const line = editor.topLine();
            editor.active = false;
            if (line !== noteView.editorLine) {
                markdown.keptLine = line;
                markdown.keptOffset = 0;
            }
            markdown.showKeptPlace();
        }
    }

    objectName: "noteView"
    status: editor.active ? editor.saveState : ""
    coversWindow: editor.focusMode
    onPlaceChanged: {
        if (noteView.place < 0)
            return;
        noteView.showLine(noteView.place);
        noteView.place = -1;
    }
    actions: [
        // NOTE-02
        DocumentAction {
            name: "editButton"
            staysOnBar: true
            enabled: noteView.workspace.documentPath !== ""
            text: editor.active ? qsTr("View mode") : qsTr("Edit mode")
            icon.source: editor.active ? "icons/eye.svg" : "icons/pencil-simple.svg"
            onTriggered: noteView.setEditing(!editor.active)
        },
        // Edit mode has its own find, in the toolbar of the editor.
        DocumentAction {
            name: "findButton"
            shown: !editor.active
            enabled: noteView.workspace.documentPath !== ""
            text: qsTr("Find in the note")
            icon.source: "icons/magnifying-glass.svg"
            onTriggered: noteView.openFind()
        }
    ]
    information: Component {
        NoteInformation {
            session: noteSession
        }
    }

    NoteSession {
        id: noteSession

        workspace: noteView.workspace
    }

    Shortcut {
        sequences: [StandardKey.Find]
        enabled: noteView.visible && noteView.workspace.documentPath !== "" && !editor.active
        onActivated: noteView.openFind()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ToolBar {
            id: findBar

            objectName: "findBar"
            visible: false
            Layout.fillWidth: true

            ColumnLayout {
                anchors.fill: parent
                spacing: noteView.maps.spacing.margin.marginXXS

                RowLayout {
                    spacing: noteView.maps.spacing.margin.marginXXS
                    Layout.fillWidth: true

                    TextField {
                        id: findField

                        objectName: "findField"
                        placeholderText: qsTr("Find in the note")
                        Layout.fillWidth: true
                        onAccepted: noteView.findNext(false)
                        Keys.onEscapePressed: noteView.closeFind()
                    }

                    Label {
                        visible: findField.text !== "" && !editor.active
                        variant: Label.BodySmall
                        text: markdown.matchCount > 0 ? qsTr("%1 of %2").arg(markdown.currentMatch + 1).arg(markdown.matchCount) : qsTr("No match")
                        color: noteView.maps.colors.text.colorTextSecondary
                    }

                    FindButton {
                        enabled: editor.active ? findField.text !== "" : markdown.matchCount > 0
                        text: qsTr("Previous match")
                        icon.source: "icons/caret-up.svg"
                        onClicked: noteView.findNext(true)
                    }

                    FindButton {
                        objectName: "nextMatchButton"
                        enabled: editor.active ? findField.text !== "" : markdown.matchCount > 0
                        text: qsTr("Next match")
                        icon.source: "icons/caret-down.svg"
                        onClicked: noteView.findNext(false)
                    }

                    FindButton {
                        text: qsTr("End the search")
                        icon.source: "icons/x.svg"
                        onClicked: noteView.closeFind()
                    }
                }

                // The replace of edit mode, with regular expressions and an
                // empty replacement.
                GridLayout {
                    id: replaceGrid

                    readonly property bool narrow: findBar.width < 600

                    visible: editor.active
                    columns: replaceGrid.narrow ? 2 : 4
                    columnSpacing: noteView.maps.spacing.margin.marginXXS
                    rowSpacing: noteView.maps.spacing.margin.marginXXS
                    Layout.fillWidth: true

                    TextField {
                        id: replaceField

                        objectName: "replaceField"
                        placeholderText: qsTr("Replace with")
                        Layout.fillWidth: true
                        Layout.columnSpan: replaceGrid.narrow ? 2 : 1
                        Keys.onEscapePressed: noteView.closeFind()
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
                configuration: noteView.configuration
                findText: findBar.visible && !editor.active ? findField.text : ""
                onEditRequested: noteView.setEditing(true)
                onFolderShown: noteView.folderShown()
                onFailed: message => noteView.failed(message)
                onNotified: message => noteView.notified(message)
            }

            NoteEditor {
                id: editor

                workspace: noteView.workspace
                session: noteSession
                configuration: noteView.configuration
                onFailed: message => noteView.failed(message)
                onNotified: message => noteView.notified(message)
                onFindRequested: noteView.openFind()
            }
        }
    }

    component FindButton: ToolButton {
        display: AbstractButton.IconOnly
        ToolTip.text: text
        ToolTip.visible: hovered
    }
}
