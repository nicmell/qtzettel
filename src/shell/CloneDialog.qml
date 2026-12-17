pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// REPO-01: the setup of the remote, then the clone with its progress and a
// cancel button.
AdaptiveDialog {
    id: dialog

    required property SyncController sync
    required property GitHubController github
    property string repositoryTitle
    // The clone that runs came from the setup of this dialog, and not from
    // the picker of GitHub.
    property bool startedHere

    // A clone from the picker of GitHub failed.
    signal gitHubCloneFailed(message: string)

    objectName: "cloneDialog"
    title: qsTr("Clone a Git repository")
    acceptText: qsTr("Clone")
    acceptEnabled: setupForm.complete && dialog.repositoryTitle.trim() !== "" && !dialog.sync.cloning
    onAccepted: {
        dialog.startedHere = true;
        errorLabel.text = "";
        actions.clone(dialog.repositoryTitle, setupForm.setup());
    }

    SyncActions {
        id: actions

        controller: dialog.sync
    }

    GitSetupForm {
        id: setupForm

        github: dialog.github
        keys: dialog.sync.keys
        Layout.fillWidth: true
    }

    Label {
        id: errorLabel

        visible: text !== ""
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        Layout.fillWidth: true
    }

    Connections {
        target: dialog.sync

        // A URL that the controller refuses fails before the clone starts.
        function onCloningChanged() {
            if (dialog.sync.cloning)
                progressDialog.open();
            else
                progressDialog.close();
        }

        function onCloned() {
            dialog.startedHere = false;
            setupForm.clearSecret();
        }

        function onCloneFailed(message: string) {
            const startedHere = dialog.startedHere;
            dialog.startedHere = false;
            if (!startedHere) {
                dialog.gitHubCloneFailed(message);
                return;
            }
            errorLabel.text = message;
            dialog.open();
        }
    }

    AdaptiveDialog {
        id: progressDialog

        objectName: "cloneProgress"
        title: qsTr("Cloning")
        acceptText: qsTr("Cancel clone")
        acceptRole: Button.Danger
        showsCancel: false
        onAccepted: actions.cancelClone()

        ProgressBar {
            indeterminate: true
            Layout.fillWidth: true
        }
    }
}
