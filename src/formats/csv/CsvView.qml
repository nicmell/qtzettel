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

    objectName: "csvView"
    status: tableSession.status

    CsvSession {
        id: tableSession

        workspace: view.workspace
        configuration: view.configuration
        font.pixelSize: view.maps.typography.text.fontSize
        cellPadding: view.maps.spacing.padding.paddingBase
        onFailed: message => view.failed(message)
        onNotified: message => view.notified(message)
    }

    CsvGrid {
        id: grid

        anchors.fill: parent
        visible: !tableSession.tooLarge
        focus: true
        session: tableSession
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
}
