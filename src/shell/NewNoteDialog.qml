pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// NOTE-04: asks for the title of a new note, and shows the name of its file.
AdaptiveDialog {
    id: dialog

    // The name of the file that the note gets.
    property string fileName
    readonly property string noteTitle: titleField.text

    objectName: "newNoteDialog"
    title: qsTr("New note")
    acceptText: qsTr("Create")
    acceptEnabled: titleField.text.trim() !== ""
    onOpenedChanged: {
        if (dialog.opened) {
            titleField.clear();
            titleField.forceActiveFocus();
        }
    }

    TextField {
        id: titleField

        objectName: "newNoteTitle"
        placeholderText: qsTr("Title")
        Layout.fillWidth: true
        onAccepted: dialog.accept()
    }

    Label {
        objectName: "newNoteFileName"
        visible: titleField.text.trim() !== ""
        variant: Label.BodySmall
        text: dialog.fileName
        textFormat: Text.PlainText
        elide: Text.ElideMiddle
        color: dialog.maps.colors.text.colorTextSecondary
        Layout.fillWidth: true
    }
}
