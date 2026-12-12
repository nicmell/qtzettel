pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// GIT-06: the SSH key of a remote: a key of the key manager, or a pasted key
// with its passphrase.
ColumnLayout {
    id: fields

    required property KeyListModel keys
    // The user pastes a key in place of a key of the key manager.
    readonly property bool pasting: pasteSwitch.checked || keyBox.count === 0
    readonly property bool complete: fields.pasting ? privateKeyField.text.trim() !== "" : keyBox.currentIndex >= 0
    // The keys sshKey, privateKey and passphrase of a setup of SyncController.
    readonly property string keyId: fields.pasting || keyBox.currentIndex < 0 ? "" : keyBox.currentValue
    readonly property string privateKey: fields.pasting ? privateKeyField.text : ""
    readonly property string passphrase: fields.pasting ? passphraseField.text : ""
    readonly property MapTokens maps: Theme.maps as MapTokens

    function clear() {
        privateKeyField.clear();
        passphraseField.clear();
    }

    spacing: fields.maps.spacing.margin.marginXS

    FieldLabel {
        visible: !fields.pasting
        text: qsTr("SSH key")
    }

    ComboBox {
        id: keyBox

        objectName: "sshKeyBox"
        visible: !fields.pasting
        model: fields.keys
        textRole: "name"
        valueRole: "keyId"
        Layout.fillWidth: true
    }

    Switch {
        id: pasteSwitch

        objectName: "pasteKeySwitch"
        visible: keyBox.count > 0
        text: qsTr("Paste a private key")
        Layout.fillWidth: true
    }

    FieldLabel {
        visible: fields.pasting
        text: qsTr("Private key, in PEM or in the OpenSSH format")
    }

    TextArea {
        id: privateKeyField

        objectName: "privateKeyField"
        visible: fields.pasting
        wrapMode: TextEdit.WrapAnywhere
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        Layout.fillWidth: true
        Layout.preferredHeight: 120
    }

    FieldLabel {
        visible: fields.pasting
        text: qsTr("Passphrase, empty for a key with none. A key in the OpenSSH format meets its passphrase only at the first connection")
    }

    TextField {
        id: passphraseField

        objectName: "passphraseField"
        visible: fields.pasting
        echoMode: TextInput.Password
        Layout.fillWidth: true
    }

    component FieldLabel: Label {
        color: fields.maps.colors.text.colorTextSecondary
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Layout.topMargin: fields.maps.spacing.margin.marginXS
    }
}
