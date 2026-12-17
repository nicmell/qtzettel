pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib

// NOTE-16 to NOTE-18: the counts, the backlinks and the ID of the open note,
// and the buttons of its rename and its delete.
AdaptiveDialog {
    id: dialog

    required property Workspace workspace
    required property NoteSession session

    signal renameRequested
    signal deleteRequested

    objectName: "noteInfoDialog"
    title: qsTr("Note information")
    acceptText: qsTr("Close")
    showsCancel: false

    OpenNote {
        id: openNote

        session: dialog.session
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
            text: qsTr("Words")
            color: dialog.maps.colors.text.colorTextSecondary
        }

        Label {
            objectName: "infoWords"
            text: openNote.words
        }

        Label {
            text: qsTr("Characters")
            color: dialog.maps.colors.text.colorTextSecondary
        }

        Label {
            objectName: "infoCharacters"
            text: openNote.characters
        }

        Label {
            text: qsTr("Reading time")
            color: dialog.maps.colors.text.colorTextSecondary
        }

        Label {
            objectName: "infoReadingTime"
            text: qsTr("%n min", "", openNote.readingMinutes)
        }

        Label {
            text: qsTr("Backlinks")
            color: dialog.maps.colors.text.colorTextSecondary
        }

        Label {
            objectName: "infoBacklinks"
            text: backlinks.count
        }

        Label {
            text: qsTr("Note ID")
            color: dialog.maps.colors.text.colorTextSecondary
        }

        Label {
            objectName: "infoNoteId"
            text: openNote.noteId !== "" ? openNote.noteId : qsTr("None")
            textFormat: Text.PlainText
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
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
