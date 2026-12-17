pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// NOTE-04: asks for the title of a new document of a format, and shows the
// name of its file. The title of the dialog is the label of the format in the
// menu "New".
AdaptiveDialog {
    id: dialog

    // The ID of the format of the document.
    property string formatId
    // The name of the file that the document gets.
    property string fileName
    readonly property string documentTitle: titleField.text

    objectName: "newNoteDialog"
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
