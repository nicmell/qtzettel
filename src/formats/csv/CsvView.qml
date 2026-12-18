pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// The open CSV file as a table that the user can edit.
DocumentView {
    id: view

    readonly property MapTokens maps: Theme.maps as MapTokens
    // The format bar has no room for the five controls: a button shows the
    // format in short, and opens them in a sheet.
    readonly property bool compactBar: barControls.rowWidth + counts.implicitWidth + barRow.spacing > formatBar.availableWidth

    // The menu of a row, of a column or of a cell.
    property string menuKind: "cell"
    readonly property bool editable: !tableSession.readOnly
    readonly property bool shownTable: !tableSession.tooLarge

    // GRID-07: the command of a key of the grid.
    function run(command: string) {
        switch (command) {
        case "copy":
            tableSession.copy();
            break;
        case "cut":
            tableSession.cut();
            break;
        case "paste":
            tableSession.paste();
            break;
        case "undo":
            tableSession.undo();
            break;
        case "redo":
            tableSession.redo();
            break;
        case "selectAll":
            tableSession.selectAll();
            break;
        case "clear":
            tableSession.clear();
            break;
        case "moveRowsUp":
            tableSession.moveRowsUp();
            break;
        case "moveRowsDown":
            tableSession.moveRowsDown();
            break;
        case "moveColumnsLeft":
            tableSession.moveColumnsLeft();
            break;
        case "moveColumnsRight":
            tableSession.moveColumnsRight();
            break;
        }
    }

    objectName: "csvView"
    status: tableSession.status
    actions: [undoAction, redoAction, addRowAboveAction, addRowBelowAction, deleteRowsAction, moveRowsUpAction, moveRowsDownAction, addColumnLeftAction, addColumnRightAction, deleteColumnsAction, moveColumnsLeftAction, moveColumnsRightAction, renameColumnAction, clearAction, cutAction, copyAction, pasteAction, selectAllAction, convertAction]

    information: Component {
        GridLayout {
            columns: 2
            columnSpacing: view.maps.spacing.margin.marginBase
            rowSpacing: view.maps.spacing.margin.marginXS

            Label {
                text: qsTr("Table")
                color: view.maps.colors.text.colorTextSecondary
            }

            Label {
                objectName: "infoCsvCounts"
                text: tableSession.counts
                textFormat: Text.PlainText
            }

            Label {
                text: qsTr("Format")
                color: view.maps.colors.text.colorTextSecondary
            }

            Label {
                objectName: "infoCsvFormat"
                text: tableSession.formatText
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
        }
    }

    DocumentAction {
        id: undoAction

        name: "csvUndoButton"
        shown: view.shownTable
        text: qsTr("Undo")
        icon.source: "icons/arrow-counter-clockwise.svg"
        staysOnBar: true
        enabled: view.editable && tableSession.canUndo
        onTriggered: tableSession.undo()
    }

    DocumentAction {
        id: redoAction

        name: "csvRedoButton"
        shown: view.shownTable
        text: qsTr("Redo")
        icon.source: "icons/arrow-clockwise.svg"
        staysOnBar: true
        enabled: view.editable && tableSession.canRedo
        onTriggered: tableSession.redo()
    }

    DocumentAction {
        id: addRowAboveAction

        name: "csvAddRowAboveButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Add row above")
        enabled: view.editable
        onTriggered: tableSession.addRowAbove()
    }

    DocumentAction {
        id: addRowBelowAction

        name: "csvAddRowBelowButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Add row below")
        enabled: view.editable
        onTriggered: tableSession.addRowBelow()
    }

    DocumentAction {
        id: deleteRowsAction

        name: "csvDeleteRowsButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Delete rows")
        enabled: view.editable && tableSession.hasCurrent
        onTriggered: tableSession.deleteRows()
    }

    DocumentAction {
        id: moveRowsUpAction

        name: "csvMoveRowsUpButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Move row up")
        enabled: view.editable && tableSession.hasCurrent
        onTriggered: tableSession.moveRowsUp()
    }

    DocumentAction {
        id: moveRowsDownAction

        name: "csvMoveRowsDownButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Move row down")
        enabled: view.editable && tableSession.hasCurrent
        onTriggered: tableSession.moveRowsDown()
    }

    DocumentAction {
        id: addColumnLeftAction

        name: "csvAddColumnLeftButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Add column left")
        enabled: view.editable
        onTriggered: tableSession.addColumnLeft()
    }

    DocumentAction {
        id: addColumnRightAction

        name: "csvAddColumnRightButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Add column right")
        enabled: view.editable
        onTriggered: tableSession.addColumnRight()
    }

    DocumentAction {
        id: deleteColumnsAction

        name: "csvDeleteColumnsButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Delete columns")
        enabled: view.editable && tableSession.hasCurrent
        onTriggered: tableSession.deleteColumns()
    }

    DocumentAction {
        id: moveColumnsLeftAction

        name: "csvMoveColumnsLeftButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Move column left")
        enabled: view.editable && tableSession.hasCurrent
        onTriggered: tableSession.moveColumnsLeft()
    }

    DocumentAction {
        id: moveColumnsRightAction

        name: "csvMoveColumnsRightButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Move column right")
        enabled: view.editable && tableSession.hasCurrent
        onTriggered: tableSession.moveColumnsRight()
    }

    DocumentAction {
        id: renameColumnAction

        name: "csvRenameColumnButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Rename column")
        enabled: view.editable && tableSession.hasCurrent && tableSession.header
        onTriggered: tableSession.renameColumn()
    }

    DocumentAction {
        id: clearAction

        name: "csvClearButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Clear")
        enabled: view.editable && tableSession.hasCurrent
        onTriggered: tableSession.clear()
    }

    DocumentAction {
        id: cutAction

        name: "csvCutButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Cut")
        enabled: view.editable && tableSession.hasCurrent
        onTriggered: tableSession.cut()
    }

    DocumentAction {
        id: copyAction

        name: "csvCopyButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Copy")
        enabled: tableSession.hasCurrent
        onTriggered: tableSession.copy()
    }

    DocumentAction {
        id: pasteAction

        name: "csvPasteButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Paste")
        enabled: view.editable
        onTriggered: tableSession.paste()
    }

    DocumentAction {
        id: selectAllAction

        name: "csvSelectAllButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Select all")
        onTriggered: tableSession.selectAll()
    }

    DocumentAction {
        id: convertAction

        name: "csvConvertButton"
        shown: view.shownTable
        staysInMenu: true
        text: qsTr("Convert…")
        enabled: tableSession.error === "" && !tableSession.changingFormat
        onTriggered: convertDialog.open()
    }

    CsvSession {
        id: tableSession

        workspace: view.workspace
        configuration: view.configuration
        font.pixelSize: view.maps.typography.text.fontSize
        cellPadding: view.maps.spacing.padding.paddingBase
        onFailed: message => view.failed(message)
        onNotified: message => view.notified(message)
        onConverted: path => view.notified(qsTr("Converted to %1").arg(path))
        onConvertFailed: message => view.failed(message)
    }

    ColumnLayout {
        anchors.fill: parent
        visible: !tableSession.tooLarge
        spacing: 0

        Rectangle {
            objectName: "csvErrorBanner"
            visible: tableSession.error !== ""
            color: view.maps.colors.status.colorErrorBg
            implicitHeight: errorRow.implicitHeight + 2 * view.maps.spacing.padding.paddingSM
            Layout.fillWidth: true

            RowLayout {
                id: errorRow

                anchors.fill: parent
                anchors.margins: view.maps.spacing.padding.paddingSM
                spacing: view.maps.spacing.margin.marginSM

                Label {
                    objectName: "csvErrorText"
                    text: tableSession.error
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: view.maps.colors.status.colorErrorText
                    Layout.fillWidth: true
                }

                Button {
                    objectName: "csvChangeFormatButton"
                    text: qsTr("Change format")
                    onClicked: formatSheet.open()
                }
            }
        }

        CsvGrid {
            id: grid

            focus: true
            session: tableSession
            Layout.fillWidth: true
            Layout.fillHeight: true
            onCurrentRequested: (row, column) => tableSession.setCurrent(row, column)
            onOpenRequested: (row, column, text) => {
                tableSession.openCell(row, column);
                if (text !== undefined)
                    tableSession.typed = text;
            }
            onCommitRequested: (rows, columns) => {
                if (tableSession.commitCell())
                    tableSession.moveCurrent(rows, columns);
            }
            onDropRequested: tableSession.dropCell()
            onLineSelected: (orientation, index, modifiers) => tableSession.selectLine(orientation, index, modifiers)
            onOpenCurrentRequested: tableSession.openCurrent()
            onCommandRequested: command => view.run(command)
            onMenuRequested: (row, column, item, x, y) => {
                tableSession.selectForMenu(row, column);
                view.menuKind = row < 0 ? "column" : column < 0 ? "row" : "cell";
                lineMenu.popup(item, x, y);
            }
        }

        ToolBar {
            id: formatBar

            objectName: "csvFormatBar"
            position: ToolBar.Footer
            Layout.fillWidth: true

            RowLayout {
                id: barRow

                anchors.fill: parent
                spacing: view.maps.spacing.margin.marginSM

                CsvFormatControls {
                    id: barControls

                    visible: !view.compactBar
                    session: tableSession
                }

                Button {
                    objectName: "csvFormatButton"
                    visible: view.compactBar
                    enabled: !tableSession.changingFormat
                    text: tableSession.formatSummary
                    onClicked: formatSheet.open()
                }

                Label {
                    id: counts

                    objectName: "csvCounts"
                    text: tableSession.counts
                    textFormat: Text.PlainText
                    elide: Text.ElideLeft
                    horizontalAlignment: Text.AlignRight
                    color: view.maps.colors.text.colorTextSecondary
                    Layout.fillWidth: true
                }
            }
        }
    }

    // A file over 50 MiB.
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * view.maps.spacing.margin.marginBase, 400)
        visible: tableSession.tooLarge
        spacing: view.maps.spacing.margin.marginSM

        Label {
            objectName: "csvTooLarge"
            text: tableSession.tooLargeMessage
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            Layout.fillWidth: true
        }

        Button {
            objectName: "csvShowInFolderButton"
            text: qsTr("Show in Finder")
            Layout.alignment: Qt.AlignHCenter
            onClicked: tableSession.showInFolder()
        }
    }

    // GRID-07: the menu of a row, a column or a cell.
    Menu {
        id: lineMenu

        objectName: "csvLineMenu"

        LineMenuItem {
            action: addRowAboveAction
            kinds: ["row", "cell"]
        }
        LineMenuItem {
            action: addRowBelowAction
            kinds: ["row", "cell"]
        }
        LineMenuItem {
            action: deleteRowsAction
            kinds: ["row"]
        }
        LineMenuItem {
            action: moveRowsUpAction
            kinds: ["row"]
        }
        LineMenuItem {
            action: moveRowsDownAction
            kinds: ["row"]
        }
        LineMenuItem {
            action: addColumnLeftAction
            kinds: ["column", "cell"]
        }
        LineMenuItem {
            action: addColumnRightAction
            kinds: ["column", "cell"]
        }
        LineMenuItem {
            action: deleteColumnsAction
            kinds: ["column"]
        }
        LineMenuItem {
            action: moveColumnsLeftAction
            kinds: ["column"]
        }
        LineMenuItem {
            action: moveColumnsRightAction
            kinds: ["column"]
        }
        LineMenuItem {
            action: renameColumnAction
            kinds: ["column"]
        }
        LineMenuItem {
            action: clearAction
            kinds: ["row", "column", "cell"]
        }
        LineMenuItem {
            action: cutAction
            kinds: ["row", "column", "cell"]
        }
        LineMenuItem {
            action: copyAction
            kinds: ["row", "column", "cell"]
        }
        LineMenuItem {
            action: pasteAction
            kinds: ["row", "column", "cell"]
        }
    }

    CsvConvertDialog {
        id: convertDialog

        session: tableSession
        onAccepted: tableSession.convert(convertDialog.chosenFormat(), convertDialog.name)
    }

    AdaptiveDialog {
        id: formatSheet

        objectName: "csvFormatSheet"
        title: qsTr("Format")
        acceptText: qsTr("Done")
        showsCancel: false

        CsvFormatControls {
            vertical: true
            session: tableSession
            Layout.fillWidth: true
        }
    }

    component LineMenuItem: MenuItem {
        required property list<string> kinds

        visible: kinds.includes(view.menuKind)
        height: visible ? implicitHeight : 0
    }
}
