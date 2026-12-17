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
}
