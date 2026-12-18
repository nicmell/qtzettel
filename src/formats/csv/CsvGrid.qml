pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// The grid of the open table, with the titles of the columns and the numbers
// of the rows. It tells the view what the user does, and the view calls the
// session.
FocusScope {
    id: grid

    required property CsvSession session
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property ComponentTokens components: Theme.components as ComponentTokens
    // The dialog of a value with a line break ended with OK.
    property bool dialogAccepted
    // The font of the cells, from the style. A QFont of C++ takes the family of
    // the app instead.
    readonly property font cellFont: fontSource.font

    signal currentRequested(row: int, column: int)
    // Opens the cell with `text`, or with its value if `text` is undefined.
    signal openRequested(row: int, column: int, text: var)
    signal commitRequested(rows: int, columns: int)
    signal dropRequested
    signal lineSelected(orientation: int, index: int, modifiers: int)
    // Enter on the current cell, or on a selected title.
    signal openCurrentRequested
    // The key of a command: the name of its method of CsvSession.
    signal commandRequested(command: string)
    // The menu of a row with a column of -1, of a column with a row of -1, or
    // of a cell, at `x` and `y` of `item`.
    signal menuRequested(row: int, column: int, item: Item, x: real, y: real)

    // GRID-07: the command of a key, or "".
    function commandOf(event: KeyEvent): string {
        // qmllint disable compiler
        if (event.matches(StandardKey.Copy))
            return "copy";
        if (event.matches(StandardKey.Cut))
            return "cut";
        if (event.matches(StandardKey.Paste))
            return "paste";
        if (event.matches(StandardKey.Undo))
            return "undo";
        if (event.matches(StandardKey.Redo))
            return "redo";
        if (event.matches(StandardKey.SelectAll))
            return "selectAll";
        if (event.key === Qt.Key_Delete || (event.key === Qt.Key_Backspace && Qt.platform.os === "osx"))
            return "clear";
        // qmllint enable compiler
        if ((event.modifiers & Qt.AltModifier) === 0)
            return "";
        switch (event.key) {
        case Qt.Key_Up:
            return "moveRowsUp";
        case Qt.Key_Down:
            return "moveRowsDown";
        case Qt.Key_Left:
            return "moveColumnsLeft";
        case Qt.Key_Right:
            return "moveColumnsRight";
        }
        return "";
    }

    // A value on one line: a line break shows as a mark in the secondary
    // color.
    function shownText(value: string): string {
        if (!/[\r\n]/.test(value))
            return value;
        const escaped = value.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        return escaped.replace(/\r\n|\r|\n/g, " <font color=\"" + grid.maps.colors.text.colorTextSecondary.toString() + "\">↵</font> ");
    }

    function isMultiline(value: string): bool {
        return /[\r\n]/.test(value);
    }

    // Shows the editor of the open cell of the session.
    function showEditor() {
        if (!grid.session.cellOpen) {
            table.closeEditor();
            if (!valueDialog.opened)
                table.forceActiveFocus();
            return;
        }
        if (grid.isMultiline(grid.session.typed)) {
            table.closeEditor();
            if (!valueDialog.opened) {
                grid.dialogAccepted = false;
                valueDialog.open();
            }
            return;
        }
        if (grid.session.openRow >= 0)
            table.edit(table.index(grid.session.openRow, grid.session.openColumn));
    }

    function afterDialog() {
        if (!grid.session.cellOpen)
            return;
        if (grid.dialogAccepted && grid.session.cellError !== "") {
            grid.dialogAccepted = false;
            valueDialog.open();
            return;
        }
        grid.dropRequested();
    }

    // GRID-08: the tooltip of a cell that cuts its text, over `item`.
    function showTip(item: Item, text: string, shown: bool) {
        if (shown) {
            cellTip.parent = item;
            cellTip.text = text;
            cellTip.visible = true;
        } else if (cellTip.parent === item) {
            cellTip.visible = false;
        }
    }

    objectName: "csvGrid"

    Connections {
        target: grid.session

        // The editor that sends a key does not go away in its own handler.
        function onOpenCellChanged() {
            Qt.callLater(grid.showEditor);
        }

        // TableView closes its editor after Enter, also when the table refused
        // the text.
        function onCellErrorChanged() {
            Qt.callLater(grid.showEditor);
        }

        function onLoaded(opened: bool) {
            if (opened)
                table.clearColumnWidths();
        }

        function onColumnWidthsChanged() {
            table.forceLayout();
        }
    }

    HorizontalHeaderView {
        id: titles

        objectName: "csvTitles"
        anchors.left: table.left
        anchors.top: parent.top
        syncView: table
        clip: true
        resizableColumns: true

        delegate: HorizontalHeaderViewDelegate {
            id: title

            required property int row
            required property int column

            objectName: "csvTitle"
            z: titleEditor.active ? 1 : 0

            contentItem: Text {
                objectName: "csvTitleText"
                text: title.model[title.headerView.textRole] ?? ""
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font: title.font
                color: grid.components.delegate.color
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            TapHandler {
                onTapped: (eventPoint, button) => {
                    if (tapCount === 2)
                        grid.openRequested(-1, title.column, undefined);
                    else
                        grid.lineSelected(Qt.Horizontal, title.column, point.modifiers);
                    table.forceActiveFocus();
                }
                onLongPressed: grid.menuRequested(-1, title.column, title, point.position.x, point.position.y)
            }

            TapHandler {
                acceptedButtons: Qt.RightButton
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onTapped: eventPoint => grid.menuRequested(-1, title.column, title, eventPoint.position.x, eventPoint.position.y)
            }

            Loader {
                id: titleEditor

                anchors.fill: parent
                active: grid.session.cellOpen && grid.session.openRow === -1 && grid.session.openColumn === title.column && !grid.isMultiline(grid.session.typed)

                sourceComponent: CsvCellEditor {
                    row: -1
                    column: title.column
                    session: grid.session
                    onCommitted: (rows, columns) => grid.commitRequested(0, 0)
                    onDropped: grid.dropRequested()
                }
            }
        }
    }

    VerticalHeaderView {
        id: numbers

        objectName: "csvNumbers"
        anchors.top: table.top
        anchors.left: parent.left
        syncView: table
        clip: true

        delegate: VerticalHeaderViewDelegate {
            id: number

            required property int row
            required property int column

            objectName: "csvNumber"

            contentItem: Text {
                text: number.model[number.headerView.textRole] ?? ""
                textFormat: Text.PlainText
                font: number.font
                color: grid.components.delegate.color
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            TapHandler {
                onTapped: (eventPoint, button) => {
                    grid.lineSelected(Qt.Vertical, number.row, point.modifiers);
                    table.forceActiveFocus();
                }
                onLongPressed: grid.menuRequested(number.row, -1, number, point.position.x, point.position.y)
            }

            TapHandler {
                acceptedButtons: Qt.RightButton
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onTapped: eventPoint => grid.menuRequested(number.row, -1, number, eventPoint.position.x, eventPoint.position.y)
            }
        }
    }

    TableView {
        id: table

        objectName: "csvTable"
        anchors.left: numbers.right
        anchors.top: titles.bottom
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        focus: true
        model: grid.session.model
        selectionModel: grid.session.selection
        selectionBehavior: TableView.SelectCells
        editTriggers: TableView.NoEditTriggers
        pointerNavigationEnabled: false
        resizableColumns: true
        activeFocusOnTab: false
        boundsBehavior: Flickable.StopAtBounds
        columnWidthProvider: function (column: int): real {
            const width = table.explicitColumnWidth(column);
            if (width >= 0)
                return width;
            return grid.session.columnWidths[column] ?? -1;
        }

        ScrollBar.horizontal: ScrollBar {}
        ScrollBar.vertical: ScrollBar {}

        // GRID-04
        Keys.onPressed: event => {
            const command = grid.commandOf(event);
            if (command !== "") {
                grid.commandRequested(command);
                event.accepted = true;
                return;
            }
            if (table.currentRow < 0 || table.currentColumn < 0 || grid.session.readOnly)
                return;
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_F2) {
                if (grid.session.cellOpen)
                    grid.showEditor();
                else
                    grid.openCurrentRequested();
                event.accepted = true;
            } else if (event.text !== "" && event.text >= " " && event.text !== "\u007f" && (event.modifiers & (Qt.ControlModifier | Qt.MetaModifier)) === 0) {
                grid.openRequested(table.currentRow, table.currentColumn, event.text);
                event.accepted = true;
            }
        }

        delegate: TableViewDelegate {
            id: cell

            // The cell was current at the press of a touch.
            property bool wasCurrent
            // The text does not fit the cell.
            property bool textCut
            readonly property string value: cell.model["display"] ?? ""

            objectName: "csvCell"
            z: cell.editing ? 1 : 0

            contentItem: Text {
                objectName: "csvCellText"
                text: grid.shownText(cell.value)
                textFormat: grid.isMultiline(cell.value) ? Text.StyledText : Text.PlainText
                elide: Text.ElideRight
                maximumLineCount: 1
                font: cell.font
                color: grid.components.delegate.color
                verticalAlignment: Text.AlignVCenter
                visible: !cell.editing
                onTruncatedChanged: cell.textCut = truncated
            }

            // GRID-08
            HoverHandler {
                onHoveredChanged: grid.showTip(cell, cell.value, hovered && cell.textCut)
            }

            TapHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onTapped: {
                    table.forceActiveFocus();
                    if (tapCount === 2)
                        grid.openRequested(cell.row, cell.column, undefined);
                    else
                        grid.currentRequested(cell.row, cell.column);
                }
            }

            // GRID-06: a tap on the current cell opens it.
            TapHandler {
                acceptedDevices: PointerDevice.TouchScreen
                onPressedChanged: {
                    if (pressed)
                        cell.wasCurrent = cell.current;
                }
                onLongPressed: grid.menuRequested(cell.row, cell.column, cell, point.position.x, point.position.y)
                onTapped: {
                    table.forceActiveFocus();
                    if (cell.wasCurrent)
                        grid.openRequested(cell.row, cell.column, undefined);
                    else
                        grid.currentRequested(cell.row, cell.column);
                }
            }

            TapHandler {
                acceptedButtons: Qt.RightButton
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onTapped: eventPoint => grid.menuRequested(cell.row, cell.column, cell, eventPoint.position.x, eventPoint.position.y)
            }

            TableView.editDelegate: CsvCellEditor {
                row: cell.row
                column: cell.column
                session: grid.session
                anchors.fill: parent
                onCommitted: (rows, columns) => grid.commitRequested(rows, columns)
                onDropped: grid.dropRequested()
            }
        }
    }

    // The ToolTip of QtUiLib shows its text as rich text when it looks like
    // markup.
    ToolTip {
        id: cellTip

        delay: 500

        contentItem: Text {
            text: cellTip.text
            textFormat: Text.PlainText
            font: cellTip.font
            color: grid.components.applicationWindow.toolTipText
            wrapMode: Text.Wrap
        }
    }

    // A value with a line break.
    AdaptiveDialog {
        id: valueDialog

        title: qsTr("Edit value")
        onAccepted: {
            grid.dialogAccepted = true;
            grid.commitRequested(0, 0);
        }
        onOpenedChanged: {
            if (!valueDialog.opened)
                Qt.callLater(grid.afterDialog);
        }

        TextArea {
            objectName: "csvValueArea"
            text: grid.session.typed
            wrapMode: TextEdit.Wrap
            Layout.fillWidth: true
            Layout.preferredHeight: 200
            onTextChanged: grid.session.typed = text
        }

        Label {
            visible: grid.session.cellError !== ""
            text: grid.session.cellError
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: grid.maps.colors.status.colorErrorText
            Layout.fillWidth: true
        }
    }

    Label {
        id: fontSource

        visible: false
    }
}
