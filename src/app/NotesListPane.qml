pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQml.Models
import QtUiLib
import QtUiLib.Theme

Page {
    id: pane

    required property Workspace workspace
    required property AppConfiguration configuration
    required property bool showsMenuButton
    readonly property bool narrow: pane.Window.width < 600
    readonly property bool selecting: notes.selectionCount > 0
    readonly property MapTokens maps: Theme.maps as MapTokens
    // The drag past the top of the list that refreshes it.
    readonly property real pullDistance: pane.maps.size.control.controlHeightXL

    signal menuRequested
    signal failed(message: string)

    // A click opens a row, and toggles it during a selection. The keys of the
    // list then act on that row.
    function activate(row: int) {
        list.currentIndex = row;
        list.forceActiveFocus();
        if (pane.selecting)
            notes.toggleSelected(row);
        else
            notes.open(row);
    }

    function openRowMenu(row: int, kind: int, pinned: bool, bookmarked: bool) {
        rowMenu.path = notes.pathAt(row);
        rowMenu.editableName = notes.editableNameAt(row);
        rowMenu.isNote = kind === NoteListModel.Kind.Note;
        rowMenu.pinned = pinned;
        rowMenu.bookmarked = bookmarked;
        rowMenu.popup();
    }

    function askRename(path: string, name: string) {
        renameDialog.path = path;
        renameDialog.name = name;
        renameDialog.open();
    }

    function pick(paths: list<string>, moving: bool) {
        picker.paths = paths;
        picker.moving = moving;
        picker.open();
    }

    // The selection, or else the current row.
    function targetPaths(): list<string> {
        if (pane.selecting)
            return notes.selectedPaths;
        const path = notes.pathAt(list.currentIndex);
        return path === "" ? [] : [path];
    }

    function deleteTargets() {
        notes.moveToBin(pane.targetPaths());
        notes.clearSelection();
    }

    objectName: "notesList"

    header: ToolBar {
        contentHeight: menuButton.implicitHeight

        RowLayout {
            anchors.fill: parent
            visible: !pane.selecting
            spacing: pane.maps.spacing.margin.marginXXS

            IconButton {
                id: menuButton

                objectName: "menuButton"
                visible: pane.showsMenuButton
                text: qsTr("Menu")
                icon.source: "icons/list.svg"
                onClicked: pane.menuRequested()
            }

            Breadcrumb {
                workspace: pane.workspace
                Layout.fillWidth: true
            }

            IconButton {
                objectName: "searchButton"
                // Phase 6 builds the search.
                enabled: false
                text: qsTr("Search")
                icon.source: "icons/magnifying-glass.svg"
            }

            IconButton {
                objectName: "sortButton"
                text: qsTr("Sort")
                icon.source: pane.configuration.sortDescending ? "icons/sort-descending.svg" : "icons/sort-ascending.svg"
                onClicked: sortMenu.open()

                Menu {
                    id: sortMenu

                    y: parent.height

                    SortItem {
                        text: qsTr("Title")
                        key: AppConfiguration.SortKey.Title
                    }

                    SortItem {
                        text: qsTr("Last edit")
                        key: AppConfiguration.SortKey.Modified
                    }

                    SortItem {
                        text: qsTr("Creation")
                        key: AppConfiguration.SortKey.Created
                    }

                    SortItem {
                        text: qsTr("Word count")
                        key: AppConfiguration.SortKey.Words
                    }

                    SortItem {
                        text: qsTr("File name")
                        key: AppConfiguration.SortKey.FileName
                    }

                    SortItem {
                        text: qsTr("Open count")
                        key: AppConfiguration.SortKey.OpenCount
                    }

                    MenuSeparator {}

                    // Q-40
                    MenuItem {
                        checkable: true
                        checked: pane.configuration.sortDescending
                        text: qsTr("Reverse order")
                        onTriggered: pane.configuration.sortDescending = !pane.configuration.sortDescending
                    }
                }
            }

            IconButton {
                objectName: "layoutButton"
                text: qsTr("Layout")
                icon.source: "icons/rows.svg"
                onClicked: layoutMenu.open()

                Menu {
                    id: layoutMenu

                    y: parent.height

                    LayoutItem {
                        text: qsTr("Normal")
                        layout: AppConfiguration.ListLayout.Normal
                    }

                    LayoutItem {
                        objectName: "compactLayoutItem"
                        text: qsTr("Compact")
                        layout: AppConfiguration.ListLayout.Compact
                    }

                    MenuSeparator {}

                    RowTextItem {
                        objectName: "titleRowTextItem"
                        text: qsTr("Title")
                        rowText: AppConfiguration.RowText.Title
                    }

                    RowTextItem {
                        text: qsTr("File name")
                        rowText: AppConfiguration.RowText.FileName
                    }

                    RowTextItem {
                        text: qsTr("Title and file name")
                        rowText: AppConfiguration.RowText.TitleAndFileName
                    }
                }
            }

            IconButton {
                objectName: "refreshButton"
                text: qsTr("Refresh")
                icon.source: "icons/arrow-clockwise.svg"
                onClicked: notes.refresh()
            }
        }

        // NAV-13 and NAV-14
        RowLayout {
            objectName: "selectionBar"
            anchors.fill: parent
            visible: pane.selecting
            spacing: pane.maps.spacing.margin.marginXXS

            IconButton {
                text: qsTr("End the selection")
                icon.source: "icons/x.svg"
                onClicked: notes.clearSelection()
            }

            Label {
                text: qsTr("%n selected", "", notes.selectionCount)
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            IconButton {
                objectName: "pinSelection"
                enabled: notes.selectionHasNote
                checkable: true
                checked: notes.selectionPinned
                text: notes.selectionPinned ? qsTr("Unpin") : qsTr("Pin")
                icon.source: "icons/push-pin.svg"
                onClicked: notes.setPinned(notes.selectedPaths, !notes.selectionPinned)
            }

            IconButton {
                objectName: "bookmarkSelection"
                enabled: notes.selectionHasNote
                checkable: true
                checked: notes.selectionBookmarked
                text: notes.selectionBookmarked ? qsTr("Remove the bookmark") : qsTr("Bookmark")
                icon.source: "icons/bookmark-simple.svg"
                onClicked: notes.setBookmarked(notes.selectedPaths, !notes.selectionBookmarked)
            }

            IconButton {
                objectName: "copySelection"
                text: qsTr("Copy to")
                icon.source: "icons/copy.svg"
                onClicked: pane.pick(notes.selectedPaths, false)
            }

            IconButton {
                objectName: "moveSelection"
                text: qsTr("Move to")
                icon.source: "icons/arrow-bend-up-right.svg"
                onClicked: pane.pick(notes.selectedPaths, true)
            }

            IconButton {
                objectName: "deleteSelection"
                text: qsTr("Delete")
                icon.source: "icons/trash.svg"
                onClicked: pane.deleteTargets()
            }
        }
    }

    Shortcut {
        objectName: "refreshShortcut"
        enabled: pane.visible
        sequences: [StandardKey.Refresh]
        onActivated: notes.refresh()
    }

    Shortcut {
        objectName: "newNoteShortcut"
        enabled: pane.visible
        sequences: [StandardKey.New]
        onActivated: newNoteDialog.open()
    }

    ListView {
        id: list

        objectName: "noteList"
        anchors.fill: parent
        bottomMargin: addButton.height + 2 * pane.maps.spacing.margin.marginSM
        clip: true
        focus: true
        boundsBehavior: Flickable.DragOverBounds
        model: NoteListModel {
            id: notes

            workspace: pane.workspace
            configuration: pane.configuration
            onFailed: message => pane.failed(message)
        }
        onDragEnded: {
            if (list.verticalOvershoot < -pane.pullDistance)
                notes.refresh();
        }
        Keys.onReturnPressed: pane.activate(list.currentIndex)
        Keys.onEnterPressed: pane.activate(list.currentIndex)
        Keys.onDeletePressed: pane.deleteTargets()
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Backspace) {
                pane.deleteTargets();
                event.accepted = true;
            } else if (event.key === Qt.Key_F2 && list.currentIndex >= 0) {
                pane.askRename(notes.pathAt(list.currentIndex), notes.editableNameAt(list.currentIndex));
                event.accepted = true;
            }
        }

        delegate: DelegateChooser {
            role: "kind"

            DelegateChoice {
                roleValue: NoteListModel.Kind.Folder

                FolderRow {
                    id: folderRow

                    required property int index
                    required property int kind
                    required property bool selected

                    width: ListView.view.width
                    highlighted: folderRow.selected || (folderRow.ListView.isCurrentItem && list.activeFocus)
                    onClicked: pane.activate(folderRow.index)
                    onPressAndHold: notes.toggleSelected(folderRow.index)

                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        // Touch taps reach a handler of any button.
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onTapped: pane.openRowMenu(folderRow.index, folderRow.kind, false, false)
                    }

                    TapHandler {
                        acceptedModifiers: Qt.ControlModifier
                        gesturePolicy: TapHandler.WithinBounds
                        onTapped: notes.toggleSelected(folderRow.index)
                    }
                }
            }

            DelegateChoice {
                NoteRow {
                    id: noteRow

                    required property int index
                    required property bool bookmarked
                    required property bool selected

                    width: ListView.view.width
                    highlighted: noteRow.selected || (noteRow.ListView.isCurrentItem && list.activeFocus)
                    rowText: pane.configuration.rowText
                    compact: pane.configuration.listLayout === AppConfiguration.ListLayout.Compact
                    previewShown: pane.configuration.previewShown
                    previewLines: pane.configuration.previewLines
                    onClicked: pane.activate(noteRow.index)
                    onPressAndHold: notes.toggleSelected(noteRow.index)

                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        // Touch taps reach a handler of any button.
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onTapped: pane.openRowMenu(noteRow.index, noteRow.kind, noteRow.pinned, noteRow.bookmarked)
                    }

                    TapHandler {
                        acceptedModifiers: Qt.ControlModifier
                        gesturePolicy: TapHandler.WithinBounds
                        onTapped: notes.toggleSelected(noteRow.index)
                    }
                }
            }
        }

        ScrollBar.vertical: ScrollBar {}
    }

    Label {
        anchors.centerIn: parent
        visible: list.count === 0
        text: qsTr("No notes")
        color: pane.maps.colors.text.colorTextSecondary
    }

    // NOTE-04 and NAV-17: a click asks for a title, and the menu makes a
    // fleeting note or a folder.
    Button {
        id: addButton

        objectName: "addButton"
        x: pane.narrow ? parent.width - width - pane.maps.spacing.margin.marginBase : pane.maps.spacing.margin.marginSM
        y: parent.height - height - (pane.narrow ? pane.maps.spacing.margin.marginBase : pane.maps.spacing.margin.marginSM)
        width: pane.narrow ? implicitWidth : parent.width - 2 * pane.maps.spacing.margin.marginSM
        size: pane.narrow ? ControlSize.Large : ControlSize.Default
        role: Button.Accent
        display: pane.narrow ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
        text: qsTr("New note")
        icon.source: "icons/plus.svg"
        // A round button: the radius of the large size reaches the half height.
        Theme.overrides: pane.narrow ? ({
                components: {
                    button: {
                        borderRadiusLG: 999
                    }
                }
            }) : ({})
        onClicked: newNoteDialog.open()
        onPressAndHold: addMenu.popup()

        TapHandler {
            acceptedButtons: Qt.RightButton
            // Touch taps reach a handler of any button.
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onTapped: addMenu.popup()
        }

        Menu {
            id: addMenu

            objectName: "addMenu"

            MenuItem {
                objectName: "fleetingNoteItem"
                text: qsTr("Fleeting note")
                icon.source: "icons/lightning.svg"
                onTriggered: notes.createFleetingNote()
            }

            MenuItem {
                objectName: "newFolderItem"
                text: qsTr("New folder")
                icon.source: "icons/folder-plus.svg"
                onTriggered: {
                    folderDialog.name = "";
                    folderDialog.open();
                }
            }
        }
    }

    Menu {
        id: rowMenu

        property string path
        property string editableName
        property bool isNote
        property bool pinned
        property bool bookmarked

        objectName: "rowMenu"

        MenuItem {
            text: qsTr("Open")
            onTriggered: notes.open(notes.rowOf(rowMenu.path))
        }

        MenuItem {
            text: qsTr("Select")
            onTriggered: notes.toggleSelected(notes.rowOf(rowMenu.path))
        }

        MenuSeparator {}

        MenuItem {
            text: qsTr("Rename")
            onTriggered: pane.askRename(rowMenu.path, rowMenu.editableName)
        }

        MenuItem {
            enabled: rowMenu.isNote
            text: rowMenu.pinned ? qsTr("Unpin") : qsTr("Pin")
            onTriggered: notes.setPinned([rowMenu.path], !rowMenu.pinned)
        }

        MenuItem {
            enabled: rowMenu.isNote
            text: rowMenu.bookmarked ? qsTr("Remove the bookmark") : qsTr("Bookmark")
            onTriggered: notes.setBookmarked([rowMenu.path], !rowMenu.bookmarked)
        }

        MenuItem {
            text: qsTr("Copy to")
            onTriggered: pane.pick([rowMenu.path], false)
        }

        MenuItem {
            text: qsTr("Move to")
            onTriggered: pane.pick([rowMenu.path], true)
        }

        MenuSeparator {}

        MenuItem {
            objectName: "deleteRowItem"
            text: qsTr("Delete")
            onTriggered: notes.moveToBin([rowMenu.path])
        }
    }

    NewNoteDialog {
        id: newNoteDialog

        fileName: notes.newNoteFileName(newNoteDialog.noteTitle)
        onAccepted: notes.createNote(newNoteDialog.noteTitle)
    }

    RenameDialog {
        id: renameDialog

        objectName: "renameDialog"
        onAccepted: notes.rename(renameDialog.path, renameDialog.name)
    }

    RenameDialog {
        id: folderDialog

        objectName: "folderDialog"
        title: qsTr("New folder")
        acceptText: qsTr("Create")
        onAccepted: notes.makeFolder(folderDialog.name)
    }

    DestinationPicker {
        id: picker

        workspace: pane.workspace
        onAccepted: notes.clearSelection()
        onFailed: message => pane.failed(message)
    }

    ButtonGroup {
        id: layoutGroup
    }

    ButtonGroup {
        id: rowTextGroup
    }

    component SortItem: MenuItem {
        required property int key

        checkable: true
        autoExclusive: true
        checked: pane.configuration.sortKey === key
        onTriggered: pane.configuration.sortKey = key
    }

    component LayoutItem: MenuItem {
        required property int layout

        checkable: true
        ButtonGroup.group: layoutGroup
        checked: pane.configuration.listLayout === layout
        onTriggered: pane.configuration.listLayout = layout
    }

    component RowTextItem: MenuItem {
        required property int rowText

        checkable: true
        ButtonGroup.group: rowTextGroup
        checked: pane.configuration.rowText === rowText
        onTriggered: pane.configuration.rowText = rowText
    }
}
