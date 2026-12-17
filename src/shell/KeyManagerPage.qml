pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// KEY-01 to KEY-03 and D20: the SSH keys of the app, and the hosts whose keys
// the user trusted.
Page {
    id: page

    required property KeyListModel keys
    readonly property MapTokens maps: Theme.maps as MapTokens
    // The ID of the key that the remove dialog asks about.
    property string removedKey
    // The index of the host that the remove dialog asks about.
    property int removedHost: -1

    // An import of the import dialog runs.
    property bool importing

    signal closeRequested
    signal failed(message: string)

    function showPublicKey(name: string, line: string) {
        publicKeyDialog.title = name;
        publicKeyText.text = line;
        publicKeyDialog.open();
    }

    function forgetImport() {
        importName.clear();
        privateKeyField.clear();
        passphraseField.clear();
    }

    function forgetUnlessImporting() {
        if (!page.importing)
            page.forgetImport();
    }

    function askRemove(keyId: string, name: string) {
        const users = actions.usersOf(keyId);
        page.removedKey = keyId;
        removeDialog.title = qsTr("Remove %1").arg(name);
        removeDialog.text = users.length === 0 ? qsTr("The private key goes away, and no copy of it stays in the app.") : qsTr("These repositories sync with this key: %1. Their sync fails until each gets another key on its sync page.").arg(users.join(", "));
        removeDialog.open();
    }

    function askRemoveHost(index: int, host: string) {
        page.removedHost = index;
        removeHostDialog.text = qsTr("The next sync with %1 asks again whether to trust its key.").arg(host);
        removeHostDialog.open();
    }

    objectName: "keyManagerPage"
    Component.onCompleted: actions.load()

    KeyActions {
        id: actions

        keys: page.keys
    }

    Connections {
        target: page.keys

        function onFailed(message: string) {
            page.importing = false;
            page.failed(message);
        }

        function onAdded() {
            if (!page.importing)
                return;
            page.importing = false;
            page.forgetImport();
        }

        function onKeyFileRead(text: string) {
            privateKeyField.text = text;
        }
    }

    header: ToolBar {
        contentHeight: backButton.implicitHeight

        RowLayout {
            anchors.fill: parent

            ToolButton {
                id: backButton

                display: AbstractButton.IconOnly
                text: qsTr("Back")
                icon.source: "icons/arrow-left.svg"
                onClicked: page.closeRequested()
            }

            Label {
                variant: Label.Heading5
                elide: Label.ElideRight
                text: qsTr("SSH keys")
                Layout.fillWidth: true
            }

            ToolButton {
                objectName: "generateKeyButton"
                display: AbstractButton.IconOnly
                text: qsTr("Generate a key")
                icon.source: "icons/plus.svg"
                onClicked: {
                    generateName.clear();
                    generateDialog.open();
                }
            }

            ToolButton {
                objectName: "importKeyButton"
                display: AbstractButton.IconOnly
                text: qsTr("Import a key")
                icon.source: "icons/file-plus.svg"
                onClicked: importDialog.open()
            }
        }
    }

    Flickable {
        anchors.fill: parent
        clip: true
        contentHeight: column.implicitHeight + 2 * page.maps.spacing.padding.paddingLG
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: column

            x: page.maps.spacing.padding.paddingLG
            y: page.maps.spacing.padding.paddingLG
            width: Math.min(parent.width - 2 * x, 640)
            spacing: page.maps.spacing.margin.marginXS

            Label {
                variant: Label.Heading5
                text: qsTr("Keys")
            }

            Label {
                visible: keyList.count === 0
                text: qsTr("No keys. Generate one, or import one.")
                wrapMode: Text.Wrap
                color: page.maps.colors.text.colorTextSecondary
                Layout.fillWidth: true
            }

            Repeater {
                id: keyList

                model: page.keys

                ItemDelegate {
                    id: row

                    required property string keyId
                    required property string name
                    required property string type
                    required property string publicKey

                    objectName: "keyRow"
                    Layout.fillWidth: true
                    onClicked: page.showPublicKey(row.name, row.publicKey)

                    contentItem: RowLayout {
                        ColumnLayout {
                            spacing: 0
                            Layout.fillWidth: true

                            Label {
                                text: row.name
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Label {
                                variant: Label.BodySmall
                                text: row.type
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: page.maps.colors.text.colorTextSecondary
                                Layout.fillWidth: true
                            }
                        }

                        ToolButton {
                            objectName: "removeKeyButton"
                            display: AbstractButton.IconOnly
                            text: qsTr("Remove %1").arg(row.name)
                            icon.source: "icons/trash.svg"
                            onClicked: page.askRemove(row.keyId, row.name)
                        }
                    }
                }
            }

            Label {
                variant: Label.Heading5
                text: qsTr("Known hosts")
                Layout.topMargin: page.maps.spacing.margin.marginSM
            }

            Label {
                visible: hostList.count === 0
                text: qsTr("No known hosts. The first sync with a host asks whether to trust its key.")
                wrapMode: Text.Wrap
                color: page.maps.colors.text.colorTextSecondary
                Layout.fillWidth: true
            }

            Repeater {
                id: hostList

                model: page.keys.knownHosts

                RowLayout {
                    id: knownHost

                    required property int index
                    required property string host
                    required property string type
                    required property string fingerprint

                    objectName: "knownHostRow"
                    Layout.fillWidth: true

                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true

                        Label {
                            text: knownHost.host
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Label {
                            variant: Label.BodySmall
                            text: knownHost.type + " " + knownHost.fingerprint
                            textFormat: Text.PlainText
                            wrapMode: Text.WrapAnywhere
                            color: page.maps.colors.text.colorTextSecondary
                            Layout.fillWidth: true
                        }
                    }

                    ToolButton {
                        display: AbstractButton.IconOnly
                        text: qsTr("Remove %1").arg(knownHost.host)
                        icon.source: "icons/trash.svg"
                        onClicked: page.askRemoveHost(knownHost.index, knownHost.host)
                    }
                }
            }
        }
    }

    // KEY-03
    AdaptiveDialog {
        id: publicKeyDialog

        objectName: "publicKeyDialog"
        acceptText: qsTr("Copy")
        onAccepted: {
            publicKeyText.selectAll();
            publicKeyText.copy();
        }

        TextArea {
            id: publicKeyText

            objectName: "publicKeyText"
            readOnly: true
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.WrapAnywhere
            Layout.fillWidth: true
        }
    }

    // KEY-01
    AdaptiveDialog {
        id: generateDialog

        objectName: "generateKeyDialog"
        title: qsTr("Generate an ED25519 key")
        acceptText: qsTr("Generate")
        acceptEnabled: generateName.text.trim() !== ""
        onAccepted: actions.generate(generateName.text)

        TextField {
            id: generateName

            objectName: "generateKeyName"
            placeholderText: qsTr("Name, such as the name of this device")
            Layout.fillWidth: true
        }
    }

    // KEY-02
    AdaptiveDialog {
        id: importDialog

        objectName: "importKeyDialog"
        title: qsTr("Import a key")
        acceptText: qsTr("Import")
        acceptEnabled: importName.text.trim() !== "" && privateKeyField.text.trim() !== ""
        onAccepted: {
            page.importing = true;
            actions.importKey(importName.text, privateKeyField.text, passphraseField.text);
        }
        // A cancel forgets the key. A failed import keeps it, for another try.
        onOpenedChanged: {
            if (!importDialog.opened)
                Qt.callLater(page.forgetUnlessImporting);
        }

        TextField {
            id: importName

            objectName: "importKeyName"
            placeholderText: qsTr("Name")
            Layout.fillWidth: true
        }

        TextArea {
            id: privateKeyField

            objectName: "importKeyText"
            placeholderText: qsTr("Private key: ED25519, ECDSA or RSA, in PEM or in the OpenSSH format")
            wrapMode: TextEdit.WrapAnywhere
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            Layout.fillWidth: true
            Layout.preferredHeight: 120
        }

        Button {
            text: qsTr("Open a key file")
            onClicked: actions.pickFile()
        }

        TextField {
            id: passphraseField

            objectName: "importKeyPassphrase"
            placeholderText: qsTr("Passphrase, empty for a key with none")
            echoMode: TextInput.Password
            Layout.fillWidth: true
        }

        Label {
            text: qsTr("The app tests the passphrase of a key in PEM now. A key in the OpenSSH format meets its passphrase only at the first connection.")
            wrapMode: Text.Wrap
            color: page.maps.colors.text.colorTextSecondary
            Layout.fillWidth: true
        }
    }

    ConfirmDialog {
        id: removeDialog

        objectName: "removeKeyDialog"
        acceptText: qsTr("Remove")
        onAccepted: actions.remove(page.removedKey)
    }

    ConfirmDialog {
        id: removeHostDialog

        title: qsTr("Remove the known host")
        acceptText: qsTr("Remove")
        onAccepted: actions.removeHost(page.removedHost)
    }
}
