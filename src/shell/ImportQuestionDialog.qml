pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// IMP-04: asks whether to import the files over 100 MiB. A close with no
// answer cancels the import.
AdaptiveDialog {
    id: dialog

    // The names of the large files.
    property list<string> files
    // The question that the dialog shows has its answer.
    property bool answered: true
    // The width of the labels. Without it, a long name resizes the open
    // dialog in a binding loop.
    readonly property int labelWidth: 360

    // "Import all" gives true, and "Import without them" false.
    signal chosen(importsAll: bool)
    signal cancelled

    function ask() {
        dialog.answered = false;
        dialog.open();
    }

    // A close with no answer, by the cancel button or by a tap outside,
    // cancels the import.
    function settle() {
        if (dialog.answered)
            return;
        dialog.answered = true;
        dialog.cancelled();
    }

    objectName: "importQuestion"
    title: qsTr("Import large files?")
    acceptText: qsTr("Import all")
    acceptRole: Button.Danger
    onAccepted: {
        dialog.answered = true;
        dialog.chosen(true);
    }
    onOpenedChanged: {
        if (!dialog.opened)
            Qt.callLater(dialog.settle);
    }
    // The import ended, or the question has its answer.
    onFilesChanged: {
        if (dialog.files.length > 0)
            return;
        dialog.answered = true;
        dialog.close();
    }

    Label {
        text: qsTr("GitHub refuses a file over 100 MiB, so each sync of this repository then fails. A delete of the file does not help, because the commit still holds it.")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Layout.preferredWidth: dialog.labelWidth
    }

    Label {
        objectName: "importQuestionFiles"
        text: dialog.files.join("\n")
        textFormat: Text.PlainText
        wrapMode: Text.WrapAnywhere
        Layout.fillWidth: true
        Layout.preferredWidth: dialog.labelWidth
    }

    // The label does not fit beside the cancel button of a sheet at 360 px.
    Button {
        objectName: "importWithoutButton"
        text: qsTr("Import without them")
        onClicked: {
            dialog.answered = true;
            dialog.close();
            dialog.chosen(false);
        }
    }
}
