pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// Q-26: the files that a reset to the remote changes, and a question before
// the reset.
AdaptiveDialog {
    id: dialog

    required property SyncController sync
    // True from ask() until the plan or its failure arrives. The plan of
    // another dialog does not open this one.
    property bool asking

    // Lists the files first, and opens when the list is there.
    function ask() {
        dialog.asking = true;
        actions.planReset();
    }

    objectName: "resetDialog"
    title: qsTr("Reset to the remote")
    acceptText: qsTr("Reset")
    acceptRole: Button.Danger
    onAccepted: actions.reset()

    SyncActions {
        id: actions

        controller: dialog.sync
    }

    Connections {
        target: dialog.sync

        function onResetPlanned() {
            if (!dialog.asking)
                return;
            dialog.asking = false;
            dialog.open();
        }

        function onFailed() {
            dialog.asking = false;
        }
    }

    Label {
        text: files.count > 0 ? qsTr("The reset changes or removes these files. Local commits that the remote lacks go away.") : qsTr("No file changes.")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    ListView {
        id: files

        objectName: "resetFiles"
        clip: true
        model: dialog.sync.resetFiles
        implicitHeight: Math.min(contentHeight, 240)
        Layout.fillWidth: true

        delegate: Label {
            required property string modelData

            width: ListView.view.width
            text: modelData
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
        }
    }
}
