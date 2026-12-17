pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib
import QtUiLib.Theme

// The editor of one cell. Each change of its text goes to `typed` of the
// session.
TextField {
    id: editor

    required property int row
    required property int column
    required property CsvSession session
    readonly property MapTokens maps: Theme.maps as MapTokens

    // Enter or Tab: the text goes into the table, and the current cell moves
    // by `rows` and `columns`.
    signal committed(rows: int, columns: int)
    signal dropped

    objectName: "csvCellEditor"
    text: editor.session.typed
    invalid: editor.session.cellError !== ""
    onTextEdited: editor.session.typed = editor.text
    Component.onCompleted: {
        editor.forceActiveFocus();
        editor.cursorPosition = editor.length;
    }
    // TableView takes Enter, Tab and Escape from its editor before Keys.onPressed,
    // and closes the editor at Escape with no signal.
    Keys.onShortcutOverride: event => {
        switch (event.key) {
        case Qt.Key_Return:
        case Qt.Key_Enter:
            editor.committed(1, 0);
            break;
        case Qt.Key_Tab:
            editor.committed(0, 1);
            break;
        case Qt.Key_Backtab:
            editor.committed(0, -1);
            break;
        case Qt.Key_Escape:
            editor.dropped();
            break;
        default:
            return;
        }
        event.accepted = true;
    }
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab)
            event.accepted = true;
    }

    // C22: the reason of a refused text, under the cell.
    Rectangle {
        y: editor.height
        width: Math.max(editor.width, message.implicitWidth + 2 * editor.maps.spacing.padding.paddingXS)
        height: message.implicitHeight + 2 * editor.maps.spacing.padding.paddingXXS
        visible: editor.session.cellError !== ""
        color: editor.maps.colors.background.colorBgElevated
        border.width: 1
        border.color: editor.maps.colors.status.colorError

        Label {
            id: message

            objectName: "csvCellError"
            x: editor.maps.spacing.padding.paddingXS
            anchors.verticalCenter: parent.verticalCenter
            text: editor.session.cellError
            textFormat: Text.PlainText
            color: editor.maps.colors.status.colorErrorText
        }
    }
}
