pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// D20: asks whether to trust the key of an unknown SSH host. A sync or a
// clone waits for the answer.
AdaptiveDialog {
    id: dialog

    required property SyncController sync
    // The question that the dialog shows has its answer.
    property bool answered: true
    // The width of the labels. Without it, the text of a new question
    // resizes the open dialog in a binding loop.
    readonly property int labelWidth: 360

    // Shows the oldest question, or closes with none.
    function showQuestion() {
        if (dialog.sync.hostKeyHost === "") {
            dialog.answered = true;
            dialog.close();
            return;
        }
        dialog.answered = false;
        dialog.open();
    }

    // A close with no answer, by the cancel button or by a tap outside,
    // refuses the key.
    function settle() {
        if (dialog.answered)
            return;
        dialog.answered = true;
        actions.refuseHost();
    }

    objectName: "hostKeyDialog"
    title: qsTr("Unknown host")
    acceptText: qsTr("Trust")
    onAccepted: {
        dialog.answered = true;
        actions.trustHost();
    }
    onOpenedChanged: {
        if (!dialog.opened)
            Qt.callLater(dialog.settle);
    }

    SyncActions {
        id: actions

        controller: dialog.sync
    }

    Label {
        text: qsTr("The app has no key of this host. Trust the key only if its fingerprint is the one of the server.")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Layout.preferredWidth: dialog.labelWidth
    }

    Label {
        objectName: "hostKeyHost"
        text: dialog.sync.hostKeyHost
        textFormat: Text.PlainText
        wrapMode: Text.WrapAnywhere
        Layout.fillWidth: true
        Layout.preferredWidth: dialog.labelWidth
    }

    Label {
        objectName: "hostKeyFingerprint"
        text: dialog.sync.hostKeyFingerprint
        textFormat: Text.PlainText
        wrapMode: Text.WrapAnywhere
        Layout.fillWidth: true
        Layout.preferredWidth: dialog.labelWidth
    }
}
