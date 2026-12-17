pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib

// Asks before an action that cannot be undone.
AdaptiveDialog {
    id: dialog

    property string text

    acceptRole: Button.Danger

    Label {
        text: dialog.text
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
}
