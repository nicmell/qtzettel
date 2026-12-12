pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib

// REPO-01: the setup of the remote, then the clone with its progress and a
// cancel button.
AdaptiveDialog {
    id: dialog

    required property SyncController sync
    required property GitHubController github
    property string repositoryTitle
    // The clone came from the picker of GitHub, and has no setup here.
    property bool fromGitHub

    // A clone from the picker of GitHub failed.
    signal gitHubCloneFailed(message: string)

    // Shows the progress of a clone that another dialog started.
    function showProgress() {
        dialog.fromGitHub = true;
        progressDialog.open();
    }

    objectName: "cloneDialog"
    title: qsTr("Clone a Git repository")
    acceptText: qsTr("Clone")
    acceptEnabled: setupForm.complete && dialog.repositoryTitle.trim() !== "" && !dialog.sync.cloning
    onAccepted: {
        dialog.fromGitHub = false;
        errorLabel.text = "";
        actions.clone(dialog.repositoryTitle, setupForm.setup());
        progressDialog.open();
    }

    SyncActions {
        id: actions

        controller: dialog.sync
    }

    GitSetupForm {
        id: setupForm

        github: dialog.github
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

        function onCloned() {
            progressDialog.close();
        }

        function onCloneFailed(message: string) {
            progressDialog.close();
            if (dialog.fromGitHub) {
                dialog.gitHubCloneFailed(message);
                return;
            }
            errorLabel.text = message;
            dialog.open();
        }
    }

    // A create on GitHub before the clone failed.
    Connections {
        target: dialog.github

        function onFailed() {
            if (dialog.fromGitHub && !dialog.sync.cloning)
                progressDialog.close();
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
