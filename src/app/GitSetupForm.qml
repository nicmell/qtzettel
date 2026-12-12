pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// GIT-02, GIT-03 and GIT-06: the fields of a Git remote over HTTPS or SSH.
ColumnLayout {
    id: form

    required property GitHubController github
    required property KeyListModel keys
    readonly property string url: urlField.text.trim()
    // The forms of RemoteUrl: ssh://user@host/path, or user@host:path as scp
    // writes it.
    readonly property bool ssh: /^ssh:\/\//i.test(form.url) || (!form.url.includes("://") && /^[^@\/:\s]+@[^@\/:\s]+:/.test(form.url))
    // GIT-06: the user pastes a key in place of a key of the key manager.
    readonly property bool pasting: pasteSwitch.checked || keyBox.count === 0
    readonly property bool complete: form.url !== "" && (!form.ssh || (form.pasting ? privateKeyField.text.trim() !== "" : keyBox.currentIndex >= 0))
    readonly property MapTokens maps: Theme.maps as MapTokens
    // The user typed in the committer fields.
    property bool committerNameTyped
    property bool committerEmailTyped

    // The setup of SyncController.
    function setup(): var {
        return {
            url: urlField.text,
            branch: branchField.text,
            userName: form.ssh ? "" : userField.text,
            password: form.ssh ? "" : passwordField.text,
            credential: form.ssh ? "ssh" : "",
            sshKey: form.ssh && !form.pasting ? keyBox.currentValue : "",
            privateKey: form.ssh && form.pasting ? privateKeyField.text : "",
            passphrase: form.ssh && form.pasting ? passphraseField.text : "",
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
        privateKeyField.clear();
        passphraseField.clear();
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
        placeholderText: "https://host/notes.git, git@host:notes.git"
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
        visible: !form.ssh
        text: qsTr("User name")
    }

    TextField {
        id: userField

        visible: !form.ssh
        inputMethodHints: Qt.ImhNoAutoUppercase
        Layout.fillWidth: true
    }

    FieldLabel {
        visible: !form.ssh
        text: qsTr("Password or token")
    }

    TextField {
        id: passwordField

        objectName: "passwordField"
        visible: !form.ssh
        echoMode: TextInput.Password
        Layout.fillWidth: true
    }

    FieldLabel {
        visible: form.ssh && !form.pasting
        text: qsTr("SSH key")
    }

    ComboBox {
        id: keyBox

        objectName: "sshKeyBox"
        visible: form.ssh && !form.pasting
        model: form.keys
        textRole: "name"
        valueRole: "keyId"
        Layout.fillWidth: true
    }

    Switch {
        id: pasteSwitch

        objectName: "pasteKeySwitch"
        visible: form.ssh && keyBox.count > 0
        text: qsTr("Paste a private key")
        Layout.fillWidth: true
    }

    FieldLabel {
        visible: form.ssh && form.pasting
        text: qsTr("Private key, in PEM or in the OpenSSH format")
    }

    TextArea {
        id: privateKeyField

        objectName: "privateKeyField"
        visible: form.ssh && form.pasting
        wrapMode: TextEdit.WrapAnywhere
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        Layout.fillWidth: true
        Layout.preferredHeight: 120
    }

    FieldLabel {
        visible: form.ssh && form.pasting
        text: qsTr("Passphrase, empty for a key with none. A key in the OpenSSH format meets its passphrase only at the first connection")
    }

    TextField {
        id: passphraseField

        objectName: "passphraseField"
        visible: form.ssh && form.pasting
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
