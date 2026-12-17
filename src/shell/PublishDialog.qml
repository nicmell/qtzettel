pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// GH-05: the name of a new private repository on GitHub for the open
// repository, which then syncs to it.
AdaptiveDialog {
    id: dialog

    required property GitHubController github

    signal signInRequested

    function ask(name: string) {
        nameField.text = name;
        dialog.open();
    }

    objectName: "publishDialog"
    title: qsTr("Publish to GitHub")
    acceptText: dialog.github.signedIn ? qsTr("Publish") : qsTr("Sign in to GitHub")
    acceptEnabled: !dialog.github.signedIn || (nameField.text.trim() !== "" && !dialog.github.busy)
    onAccepted: {
        if (dialog.github.signedIn)
            actions.publish(nameField.text);
        else
            dialog.signInRequested();
    }

    GitHubActions {
        id: actions

        controller: dialog.github
    }

    Label {
        text: dialog.github.signedIn ? qsTr("A new private repository on GitHub gets the notes of this repository.") : qsTr("Sign in to GitHub with a personal access token first.")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    TextField {
        id: nameField

        objectName: "publishName"
        visible: dialog.github.signedIn
        placeholderText: qsTr("Name of the repository on GitHub")
        inputMethodHints: Qt.ImhNoAutoUppercase
        Layout.fillWidth: true
    }
}
