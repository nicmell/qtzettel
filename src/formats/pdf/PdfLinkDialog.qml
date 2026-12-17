pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// PDF-06: asks before a link of a PDF file opens an address. It opens http,
// https and mailto only, and shows any other address with no button to open
// it. After LinkDialog.qml of qpdf-reader.
AdaptiveDialog {
    id: dialog

    property url address
    // Without it, a long address makes the dialog wider than the window.
    readonly property int labelWidth: 360
    readonly property string scheme: dialog.address.toString().split(":")[0].toLowerCase()
    readonly property bool opens: dialog.scheme === "http" || dialog.scheme === "https" || dialog.scheme === "mailto"

    function ask(address: url) {
        dialog.address = address;
        dialog.open();
    }

    title: qsTr("Open link?")
    acceptText: dialog.opens ? qsTr("Open") : qsTr("Close")
    showsCancel: dialog.opens
    onAccepted: {
        if (dialog.opens)
            Qt.openUrlExternally(dialog.address);
    }

    Label {
        text: dialog.opens ? qsTr("The link opens outside the app:") : qsTr("The app does not open links of this kind:")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Layout.preferredWidth: dialog.labelWidth
    }

    Label {
        objectName: "pdfLinkAddress"
        text: dialog.address.toString()
        textFormat: Text.PlainText
        wrapMode: Text.WrapAnywhere
        Layout.fillWidth: true
        Layout.preferredWidth: dialog.labelWidth
    }
}
