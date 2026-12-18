pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// PDF-10: asks for the password of a PDF file.
AdaptiveDialog {
    id: dialog

    // True after a password that did not open the file.
    property bool rejected
    readonly property string password: field.text

    title: qsTr("Password")
    acceptText: qsTr("Open")
    acceptEnabled: field.text !== ""
    onOpenedChanged: {
        if (dialog.opened) {
            field.text = "";
            field.forceActiveFocus();
        }
    }

    Label {
        text: dialog.rejected ? qsTr("The password is wrong. Try again.") : qsTr("This file is protected by a password.")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    TextField {
        id: field

        objectName: "pdfPasswordField"
        echoMode: TextInput.Password
        Layout.fillWidth: true
        onAccepted: dialog.accept()
    }
}
