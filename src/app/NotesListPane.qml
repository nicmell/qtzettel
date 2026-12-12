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
    readonly property MapTokens maps: Theme.maps as MapTokens
    // The drag past the top of the list that refreshes it.
    readonly property real pullDistance: pane.maps.size.control.controlHeightXL

    signal menuRequested
    signal failed(message: string)

    objectName: "notesList"

    header: ToolBar {
        contentHeight: menuButton.implicitHeight

        RowLayout {
            anchors.fill: parent
            spacing: pane.maps.spacing.margin.marginXXS

            BarButton {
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

            BarButton {
                objectName: "searchButton"
                // Phase 6 builds the search.
                enabled: false
                text: qsTr("Search")
                icon.source: "icons/magnifying-glass.svg"
            }

            BarButton {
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

            BarButton {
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
                        text: qsTr("Compact")
                        layout: AppConfiguration.ListLayout.Compact
                    }
                    MenuSeparator {}
                    RowTextItem {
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

            BarButton {
                objectName: "refreshButton"
                text: qsTr("Refresh")
                icon.source: "icons/arrow-clockwise.svg"
                onClicked: notes.refresh()
            }
        }
    }

    Shortcut {
        sequences: [StandardKey.Refresh]
        onActivated: notes.refresh()
    }

    ListView {
        id: list

        objectName: "noteList"
        anchors.fill: parent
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
        Keys.onReturnPressed: notes.open(list.currentIndex)
        Keys.onEnterPressed: notes.open(list.currentIndex)

        delegate: DelegateChooser {
            role: "kind"

            DelegateChoice {
                roleValue: NoteListModel.Kind.Folder

                FolderRow {
                    id: folderRow

                    required property int index

                    width: ListView.view.width
                    highlighted: folderRow.ListView.isCurrentItem && list.activeFocus
                    onClicked: notes.open(folderRow.index)
                }
            }

            DelegateChoice {
                NoteRow {
                    id: noteRow

                    required property int index

                    width: ListView.view.width
                    highlighted: noteRow.ListView.isCurrentItem && list.activeFocus
                    rowText: pane.configuration.rowText
                    compact: pane.configuration.listLayout === AppConfiguration.ListLayout.Compact
                    previewShown: pane.configuration.previewShown
                    previewLines: pane.configuration.previewLines
                    onClicked: notes.open(noteRow.index)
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

    component BarButton: ToolButton {
        display: AbstractButton.IconOnly
        ToolTip.text: text
        ToolTip.visible: hovered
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
        autoExclusive: true
        checked: pane.configuration.listLayout === layout
        onTriggered: pane.configuration.listLayout = layout
    }

    component RowTextItem: MenuItem {
        required property int rowText

        checkable: true
        autoExclusive: true
        checked: pane.configuration.rowText === rowText
        onTriggered: pane.configuration.rowText = rowText
    }
}
