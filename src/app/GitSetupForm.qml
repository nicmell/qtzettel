pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// GIT-02 and GIT-03: the fields of a Git remote over HTTPS.
ColumnLayout {
    id: form

    required property GitHubController github
    readonly property bool complete: urlField.text.trim() !== ""
    readonly property MapTokens maps: Theme.maps as MapTokens
    // The user typed in the committer fields.
    property bool committerNameTyped
    property bool committerEmailTyped

    // The setup of SyncController.
    function setup(): var {
        return {
            url: urlField.text,
            branch: branchField.text,
            userName: userField.text,
            password: passwordField.text,
            committerName: committerNameField.text,
            committerEmail: committerEmailField.text,
            commitMessage: messageField.text
        };
    }

    // The committer of the GitHub account is the value of each committer
    // field that the user has not typed in.
    function fillCommitter() {
        if (!form.committerNameTyped)
            committerNameField.text = form.github.name !== "" ? form.github.name : form.github.login;
        if (!form.committerEmailTyped)
            committerEmailField.text = form.github.email;
    }

    // After a success. A failure keeps the token, so the user does not type
    // it again.
    function clearSecret() {
        passwordField.clear();
    }

    spacing: form.maps.spacing.margin.marginXS

    Component.onCompleted: form.fillCommitter()

    Connections {
        target: form.github

        function onAccountChanged() {
            form.fillCommitter();
        }
    }

    FieldLabel {
        text: qsTr("Remote URL")
    }

    TextField {
        id: urlField

        objectName: "remoteUrlField"
        placeholderText: "https://host/notes.git"
        inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
        Layout.fillWidth: true
    }

    FieldLabel {
        text: qsTr("Branch, empty for the default branch of the remote")
    }

    TextField {
        id: branchField

        Layout.fillWidth: true
    }

    FieldLabel {
        text: qsTr("User name")
    }

    TextField {
        id: userField

        inputMethodHints: Qt.ImhNoAutoUppercase
        Layout.fillWidth: true
    }

    FieldLabel {
        text: qsTr("Password or token")
    }

    TextField {
        id: passwordField

        objectName: "passwordField"

        echoMode: TextInput.Password
        Layout.fillWidth: true
    }

    FieldLabel {
        text: qsTr("Committer name")
    }

    TextField {
        id: committerNameField

        objectName: "committerName"
        Layout.fillWidth: true
        onTextEdited: form.committerNameTyped = true
    }

    FieldLabel {
        text: qsTr("Committer email")
    }

    TextField {
        id: committerEmailField

        inputMethodHints: Qt.ImhEmailCharactersOnly
        Layout.fillWidth: true
        onTextEdited: form.committerEmailTyped = true
    }

    FieldLabel {
        text: qsTr("Commit message, with date patterns such as $$yyyy-MM-dd$$")
    }

    TextField {
        id: messageField

        placeholderText: "Sync $$yyyy-MM-dd HH:mm$$"
        Layout.fillWidth: true
    }

    component FieldLabel: Label {
        color: form.maps.colors.text.colorTextSecondary
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Layout.topMargin: form.maps.spacing.margin.marginXS
    }
}
