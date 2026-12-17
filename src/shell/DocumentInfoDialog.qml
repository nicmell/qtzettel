pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// NOTE-16 and NOTE-17: the file of the open document, its backlinks and the
// rows of its format, and the buttons of its rename and its delete.
AdaptiveDialog {
    id: dialog

    required property Workspace workspace
    // The rows of the format of the document, or null.
    required property Component information

    signal renameRequested
    signal deleteRequested

    objectName: "noteInfoDialog"
    title: qsTr("Information")
    acceptText: qsTr("Close")
    showsCancel: false
    onOpenedChanged: {
        if (dialog.opened)
            documentFile.read();
    }

    DocumentFile {
        id: documentFile

        workspace: dialog.workspace
    }

    BacklinkModel {
        id: backlinks

        workspace: dialog.workspace
    }

    GridLayout {
        columns: 2
        columnSpacing: dialog.maps.spacing.margin.marginBase
        rowSpacing: dialog.maps.spacing.margin.marginXS
        Layout.fillWidth: true

        Label {
            text: qsTr("Name")
            color: dialog.maps.colors.text.colorTextSecondary
        }

        Label {
            objectName: "infoName"
            text: documentFile.name
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            Layout.fillWidth: true
        }

        Label {
            text: qsTr("Folder")
            color: dialog.maps.colors.text.colorTextSecondary
        }

        Label {
            objectName: "infoFolder"
            text: documentFile.folder !== "" ? documentFile.folder : qsTr("Root of the repository")
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            Layout.fillWidth: true
        }

        Label {
            text: qsTr("Size")
            color: dialog.maps.colors.text.colorTextSecondary
        }

        Label {
            objectName: "infoSize"
            text: documentFile.size >= 0 ? Qt.locale().formattedDataSize(documentFile.size) : ""
        }

        Label {
            text: qsTr("Modified")
            color: dialog.maps.colors.text.colorTextSecondary
        }

        Label {
            objectName: "infoModified"
            text: documentFile.modified.toLocaleString(Qt.locale(), Locale.ShortFormat)
        }

        // NOTE-12
        Label {
            text: qsTr("Opens")
            color: dialog.maps.colors.text.colorTextSecondary
        }

        Label {
            objectName: "infoOpenCount"
            text: documentFile.openCount
        }

        Label {
            text: qsTr("Backlinks")
            color: dialog.maps.colors.text.colorTextSecondary
        }

        Label {
            objectName: "infoBacklinks"
            text: backlinks.count
        }
    }

    Loader {
        sourceComponent: dialog.information
        Layout.fillWidth: true
    }

    // NOTE-17: no share in version 1.
    RowLayout {
        spacing: dialog.maps.spacing.margin.marginXS
        Layout.fillWidth: true

        Button {
            objectName: "infoRenameButton"
            text: qsTr("Rename")
            onClicked: {
                dialog.close();
                dialog.renameRequested();
            }
        }

        Button {
            objectName: "infoDeleteButton"
            role: Button.Danger
            text: qsTr("Delete")
            onClicked: {
                dialog.close();
                dialog.deleteRequested();
            }
        }
    }
}
