pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib

// D20: asks whether to trust the key of an unknown SSH host. A sync or a
// clone waits for the answer.
AdaptiveDialog {
    id: dialog

    required property SyncController sync
    // The user trusted the key before the dialog closed.
    property bool trusted

    function refuseUnlessTrusted() {
        if (!dialog.trusted)
            actions.refuseHost();
    }

    objectName: "hostKeyDialog"
    title: qsTr("Unknown host")
    acceptText: qsTr("Trust")
    onAccepted: {
        dialog.trusted = true;
        actions.trustHost();
    }
    // A close with no accept, by the cancel button or by a tap outside,
    // refuses the key.
    onOpenedChanged: {
        if (dialog.opened)
            dialog.trusted = false;
        else
            Qt.callLater(dialog.refuseUnlessTrusted);
    }

    SyncActions {
        id: actions

        controller: dialog.sync
    }

    Label {
        text: qsTr("The app has no key of this host. Trust the key only if its fingerprint is the one of the server.")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Label {
        objectName: "hostKeyHost"
        text: dialog.sync.hostKeyHost
        textFormat: Text.PlainText
        wrapMode: Text.WrapAnywhere
        Layout.fillWidth: true
    }

    Label {
        objectName: "hostKeyFingerprint"
        text: dialog.sync.hostKeyFingerprint
        textFormat: Text.PlainText
        wrapMode: Text.WrapAnywhere
        Layout.fillWidth: true
    }
}
