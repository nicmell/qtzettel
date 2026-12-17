import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// NOTE-16 and NOTE-18: the counts and the ID of the open note, under the rows
// of its file in the information dialog.
GridLayout {
    id: information

    required property NoteSession session
    readonly property MapTokens maps: Theme.maps as MapTokens

    columns: 2
    columnSpacing: information.maps.spacing.margin.marginBase
    rowSpacing: information.maps.spacing.margin.marginXS

    OpenNote {
        id: openNote

        session: information.session
    }

    Label {
        text: qsTr("Words")
        color: information.maps.colors.text.colorTextSecondary
    }

    Label {
        objectName: "infoWords"
        text: openNote.words
    }

    Label {
        text: qsTr("Characters")
        color: information.maps.colors.text.colorTextSecondary
    }

    Label {
        objectName: "infoCharacters"
        text: openNote.characters
    }

    Label {
        text: qsTr("Reading time")
        color: information.maps.colors.text.colorTextSecondary
    }

    Label {
        objectName: "infoReadingTime"
        text: qsTr("%n min", "", openNote.readingMinutes)
    }

    Label {
        text: qsTr("Note ID")
        color: information.maps.colors.text.colorTextSecondary
    }

    Label {
        objectName: "infoNoteId"
        text: openNote.noteId !== "" ? openNote.noteId : qsTr("None")
        textFormat: Text.PlainText
        elide: Text.ElideRight
        Layout.fillWidth: true
    }
}
