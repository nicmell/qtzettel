pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// Asks for a name: the new name of a note or a folder, or the name of a new
// folder.
AdaptiveDialog {
    id: dialog

    // The note or the folder that the name is for, if any.
    property string path
    property alias name: nameField.text

    title: qsTr("Rename")
    acceptText: qsTr("Rename")
    acceptEnabled: nameField.text.trim() !== ""
    onOpenedChanged: {
        if (dialog.opened) {
            nameField.selectAll();
            nameField.forceActiveFocus();
        }
    }

    TextField {
        id: nameField

        objectName: "nameField"
        Layout.fillWidth: true
        onAccepted: dialog.accept()
    }
}
