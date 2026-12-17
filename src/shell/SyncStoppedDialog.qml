pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// GIT-09: the guard stopped a sync. The counts, "Open log" and "Reset to
// remote".
AdaptiveDialog {
    id: dialog

    required property SyncController sync

    signal logRequested
    signal resetRequested

    objectName: "syncStoppedDialog"
    title: qsTr("Sync stopped")
    acceptText: qsTr("Reset to remote")
    acceptRole: Button.Danger
    onAccepted: dialog.resetRequested()

    Label {
        text: qsTr("%1 of the %2 tracked files are missing in the folder, so the sync made no commit and sent nothing.").arg(dialog.sync.missingFiles).arg(dialog.sync.trackedFiles)
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Button {
        text: qsTr("Open log")
        onClicked: {
            dialog.close();
            dialog.logRequested();
        }
    }
}
