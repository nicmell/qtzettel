pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQml.Models
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

Page {
    id: pane

    required property Workspace workspace
    required property AppConfiguration configuration
    required property FormatViews formats
    required property bool showsMenuButton
    readonly property bool narrow: pane.Window.width < 600
    readonly property bool selecting: notes.selectionCount > 0
    // The row that Return opened, until the next document opens. A file of
    // another type opens in another app, and leaves the keys in the list.
    property string enteredPath
    readonly property MapTokens maps: Theme.maps as MapTokens
    // The drag past the top of the list that refreshes it.
    readonly property real pullDistance: pane.maps.size.control.controlHeightXL

    signal menuRequested
    signal failed(message: string)
    signal notified(message: string)
    // A request of another part shows the search.
    signal searchShown
    // NFR-11: the keys opened a document of the list. Its view takes the keys.
    signal documentEntered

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

    function takeFocus() {
        list.forceActiveFocus();
    }

    // The Return key on `row`.
    function enter(row: int) {
        const path = !pane.selecting && row >= 0 && !notes.isFolderAt(row) ? notes.pathAt(row) : "";
        pane.activate(row);
        if (path !== "" && pane.workspace.documentPath === path)
            pane.documentEntered();
        else
            pane.enteredPath = path;
    }

    function openRowMenu(row: int, isNote: bool, pinned: bool, bookmarked: bool) {
        rowMenu.path = notes.pathAt(row);
        rowMenu.editableName = notes.editableNameAt(row);
        rowMenu.isNote = isNote;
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

    function focusSearch() {
        search.begin();
        searchField.forceActiveFocus();
    }

    // The label of `formatId` in the menu "New", or an empty text.
    function newLabelOf(formatId: string): string {
        const entries = pane.formats.newDocuments;
        for (let index = 0; index < entries.length; ++index) {
            if (entries[index].formatId === formatId)
                return entries[index].label;
        }
        return "";
    }

    // NOTE-04: asks for the title of a new document of `formatId`.
    function askNewDocument(formatId: string) {
        newDocumentDialog.formatId = formatId;
        newDocumentDialog.open();
    }

    // IMP-02: marks the row of the folder under a drag at `x`, `y` of the
    // list.
    function trackDrop(x: real, y: real) {
        const row = list.indexAt(x + list.contentX, y + list.contentY);
        dropArea.folderRow = notes.isFolderAt(row) ? row : -1;
    }

    objectName: "notesList"

    // IMP-01: the file that the import copies, and its cancel button.
    footer: ToolBar {
        objectName: "importBar"
        visible: importer.running
        contentHeight: importCancelButton.implicitHeight

        RowLayout {
            anchors.fill: parent
            spacing: pane.maps.spacing.margin.marginXXS

            ColumnLayout {
                spacing: pane.maps.spacing.margin.marginXXS
                Layout.fillWidth: true

                Label {
                    text: qsTr("Importing %1, %2 of %3").arg(importer.current).arg(importer.currentNumber).arg(importer.fileCount)
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }

                ProgressBar {
                    indeterminate: true
                    Layout.fillWidth: true
                }
            }

            IconButton {
                id: importCancelButton

                objectName: "importCancelButton"
                text: qsTr("Cancel the import")
                icon.source: "icons/x.svg"
                onClicked: importer.cancel()
            }
        }
    }

    header: ToolBar {
        contentHeight: menuButton.implicitHeight

        RowLayout {
            anchors.fill: parent
            visible: !pane.selecting && !search.active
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
                text: qsTr("Search")
                icon.source: "icons/magnifying-glass.svg"
                onClicked: pane.focusSearch()
            }

            IconButton {
                objectName: "sortButton"
                text: qsTr("Sort")
                icon.source: pane.configuration.sortDescending ? "icons/sort-descending.svg" : "icons/sort-ascending.svg"
                onClicked: sortMenu.open()

                SortMenu {
                    id: sortMenu

                    y: parent.height
                    configuration: pane.configuration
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
            visible: pane.selecting && !search.active
            spacing: pane.maps.spacing.margin.marginXXS

            IconButton {
                text: qsTr("End the selection")
                icon.source: "icons/x.svg"
                onClicked: notes.clearSelection()
            }

            Label {
                text: pane.Window.width < 600 ? String(notes.selectionCount) : qsTr("%n selected", "", notes.selectionCount)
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

        RowLayout {
            objectName: "searchBar"
            anchors.fill: parent
            visible: search.active
            spacing: pane.maps.spacing.margin.marginXXS

            IconButton {
                objectName: "searchCloseButton"
                text: pane.narrow ? qsTr("Back") : qsTr("Close the search")
                icon.source: pane.narrow ? "icons/arrow-left.svg" : "icons/x.svg"
                onClicked: search.close()
            }

            // SRCH-02: only Enter and the search button start the search.
            SearchField {
                id: searchField

                objectName: "searchField"
                live: false
                placeholderText: qsTr("Search the notes")
                Layout.fillWidth: true
                onTextChanged: search.text = searchField.text
                onAccepted: search.start()
                onSearchButtonPressed: search.start()
                Keys.onEscapePressed: search.close()
            }
        }
    }

    Connections {
        target: pane.workspace

        function onDocumentPathChanged() {
            if (pane.enteredPath !== "" && pane.workspace.documentPath === pane.enteredPath)
                pane.documentEntered();
            if (pane.workspace.documentPath !== "")
                pane.enteredPath = "";
        }
    }

    SearchController {
        id: search

        objectName: "search"
        workspace: pane.workspace
        configuration: pane.configuration
        onRequested: pane.searchShown()
        onTextChanged: {
            if (searchField.text !== search.text)
                searchField.text = search.text;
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
        onActivated: pane.askNewDocument(notes.noteFormatId)
    }

    Shortcut {
        objectName: "searchShortcut"
        enabled: pane.visible
        sequences: ["Ctrl+Shift+F"]
        onActivated: pane.focusSearch()
    }

    ListView {
        id: list

        objectName: "noteList"
        anchors.fill: parent
        visible: !search.active
        bottomMargin: addButton.height + 2 * pane.maps.spacing.margin.marginSM
        clip: true
        focus: true
        activeFocusOnTab: true
        boundsBehavior: Flickable.DragOverBounds
        model: NoteListModel {
            id: notes

            workspace: pane.workspace
            configuration: pane.configuration
            formats: pane.formats
            onFailed: message => pane.failed(message)
        }
        onDragEnded: {
            if (list.verticalOvershoot < -pane.pullDistance)
                notes.refresh();
        }
        Keys.onReturnPressed: pane.enter(list.currentIndex)
        Keys.onEnterPressed: pane.enter(list.currentIndex)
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
                    required property bool selected

                    width: ListView.view.width
                    highlighted: folderRow.selected || (folderRow.ListView.isCurrentItem && list.activeFocus) || dropArea.folderRow === folderRow.index
                    onClicked: pane.activate(folderRow.index)
                    onPressAndHold: notes.toggleSelected(folderRow.index)

                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onTapped: pane.openRowMenu(folderRow.index, false, false, false)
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
                    required property bool isNote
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
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onTapped: pane.openRowMenu(noteRow.index, noteRow.isNote, noteRow.pinned, noteRow.bookmarked)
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

    // IMP-02: a drop of files imports them into the folder of the row under
    // the drop, or else into the open folder.
    DropArea {
        id: dropArea

        // The row of the folder under the drag, or -1.
        property int folderRow: -1

        objectName: "importDropArea"
        anchors.fill: list
        enabled: list.visible && !importer.running && pane.workspace.repositoryId !== ""
        keys: ["text/uri-list"]
        onEntered: drag => pane.trackDrop(drag.x, drag.y)
        onPositionChanged: drag => pane.trackDrop(drag.x, drag.y)
        onExited: dropArea.folderRow = -1
        onDropped: drop => {
            const folder = dropArea.folderRow >= 0 ? notes.pathAt(dropArea.folderRow) : pane.workspace.folder;
            dropArea.folderRow = -1;
            if (!drop.hasUrls)
                return;
            // Else Finder can move the file.
            drop.action = Qt.CopyAction;
            drop.accepted = true;
            importer.importUrls(drop.urls, folder);
        }
    }

    // The open folder takes a drop that is over no folder row.
    Rectangle {
        anchors.fill: list
        visible: dropArea.containsDrag && dropArea.folderRow < 0
        color: "transparent"
        border.width: 2 * pane.maps.metrics.borderWidth
        border.color: pane.maps.colors.primary.colorPrimary
    }

    Label {
        anchors.centerIn: parent
        visible: list.visible && list.count === 0
        text: qsTr("No notes")
        color: pane.maps.colors.text.colorTextSecondary
    }

    ColumnLayout {
        objectName: "searchPanel"
        anchors.fill: parent
        visible: search.active
        spacing: pane.maps.spacing.margin.marginXS

        Label {
            objectName: "searchError"
            visible: search.results.state === SearchResultModel.State.Error
            text: search.results.errorMessage
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: pane.maps.colors.status.colorErrorText
            Layout.fillWidth: true
            Layout.topMargin: pane.maps.spacing.margin.marginXS
            Layout.leftMargin: pane.maps.spacing.margin.marginSM
            Layout.rightMargin: pane.maps.spacing.margin.marginSM
        }

        // Q-15: the current folder, and the filters of the requests, in one
        // line that scrolls.
        Flickable {
            objectName: "searchChips"
            clip: true
            contentWidth: chips.implicitWidth
            implicitHeight: chips.implicitHeight
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            leftMargin: pane.maps.spacing.margin.marginSM
            rightMargin: pane.maps.spacing.margin.marginSM
            Layout.fillWidth: true
            Layout.topMargin: pane.maps.spacing.margin.marginXS

            Row {
                id: chips

                spacing: pane.maps.spacing.margin.marginXS

                Chip {
                    objectName: "currentFolderChip"
                    checkable: true
                    checked: search.currentFolder
                    text: qsTr("Current folder")
                    onToggled: search.currentFolder = checked
                }

                Repeater {
                    model: search.tags

                    Chip {
                        id: tagChip

                        required property string modelData

                        objectName: "tagChip"
                        removable: true
                        text: "#" + tagChip.modelData
                        onRemoved: search.removeTag(tagChip.modelData)
                    }
                }

                Chip {
                    visible: search.author !== ""
                    removable: true
                    text: "@" + search.author
                    onRemoved: search.removeAuthor()
                }

                Chip {
                    visible: search.attribute !== ""
                    removable: true
                    text: search.attribute
                    onRemoved: search.removeAttribute()
                }
            }
        }

        RowLayout {
            spacing: pane.maps.spacing.margin.marginXXS
            Layout.fillWidth: true
            Layout.leftMargin: pane.maps.spacing.margin.marginSM

            Label {
                objectName: "searchCount"
                visible: search.results.state === SearchResultModel.State.Results
                text: search.results.count === 1 ? qsTr("1 result") : qsTr("%1 results").arg(search.results.count)
                color: pane.maps.colors.text.colorTextSecondary
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            IconButton {
                objectName: "searchSortButton"
                text: qsTr("Sort")
                icon.source: pane.configuration.sortDescending ? "icons/sort-descending.svg" : "icons/sort-ascending.svg"
                Layout.alignment: Qt.AlignRight
                onClicked: searchSortMenu.open()

                SortMenu {
                    id: searchSortMenu

                    y: parent.height
                    configuration: pane.configuration
                }
            }
        }

        ListView {
            objectName: "searchResults"
            clip: true
            model: search.results
            Layout.fillWidth: true
            Layout.fillHeight: true

            delegate: SearchResultRow {
                id: resultRow

                required property int index

                width: ListView.view.width
                onClicked: search.openResult(resultRow.index)
            }

            ScrollBar.vertical: ScrollBar {}
        }
    }

    // NOTE-04 and NAV-17: a click asks for the title of a note, and the menu
    // makes a document of a format, a fleeting note or a folder.
    Button {
        id: addButton

        objectName: "addButton"
        visible: !search.active
        x: pane.narrow ? parent.width - width - pane.maps.spacing.margin.marginBase : pane.maps.spacing.margin.marginSM
        y: parent.height - height - (pane.narrow ? pane.maps.spacing.margin.marginBase : pane.maps.spacing.margin.marginSM)
        width: pane.narrow ? implicitWidth : parent.width - 2 * pane.maps.spacing.margin.marginSM
        size: pane.narrow ? ControlSize.Large : ControlSize.Default
        role: Button.Accent
        display: pane.narrow ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
        text: qsTr("New")
        icon.source: "icons/plus.svg"
        // A round button: the radius of the large size reaches the half height.
        Theme.overrides: pane.narrow ? ({
                components: {
                    button: {
                        borderRadiusLG: 999
                    }
                }
            }) : ({})
        onClicked: pane.askNewDocument(notes.noteFormatId)
        onPressAndHold: addMenu.popup()

        TapHandler {
            acceptedButtons: Qt.RightButton
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onTapped: addMenu.popup()
        }

        Menu {
            id: addMenu

            objectName: "addMenu"

            // An entry for each format that makes documents.
            Instantiator {
                model: pane.formats.newDocuments
                onObjectAdded: (index, object) => addMenu.insertItem(index, object as MenuItem)
                onObjectRemoved: (index, object) => addMenu.removeItem(object as MenuItem)

                MenuItem {
                    required property newDocumentEntry modelData

                    objectName: "newDocumentItem"
                    text: modelData.label
                    icon.source: modelData.icon
                    onTriggered: pane.askNewDocument(modelData.formatId)
                }
            }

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

            MenuSeparator {}

            MenuItem {
                objectName: "importFilesItem"
                enabled: !importer.running
                text: qsTr("Import files…")
                icon.source: "icons/file-arrow-down.svg"
                onTriggered: importer.pickFiles()
            }
        }
    }

    ImportController {
        id: importer

        objectName: "importer"
        workspace: pane.workspace
        configuration: pane.configuration
        formats: pane.formats
        onLargeFilesAsked: importQuestion.ask()
        onFailed: message => pane.failed(message)
        onNotified: message => pane.notified(message)
    }

    ImportQuestionDialog {
        id: importQuestion

        files: importer.largeFiles
        onChosen: importsAll => importer.importLargeFiles(importsAll)
        onCancelled: importer.cancel()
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

    NewDocumentDialog {
        id: newDocumentDialog

        formatId: notes.noteFormatId
        title: pane.newLabelOf(newDocumentDialog.formatId)
        fileName: notes.newDocumentFileName(newDocumentDialog.formatId, newDocumentDialog.documentTitle)
        onAccepted: notes.createDocument(newDocumentDialog.formatId, newDocumentDialog.documentTitle)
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
