import QtQuick
import QtQuick.Controls as Controls
import QtUiLib

// A tool button that shows only its icon, and its text in a tooltip on hover.
ToolButton {
    id: button

    display: Controls.AbstractButton.IconOnly
    // The attached ToolTip makes its popup from the module QtQuick.Controls, and an APK holds that
    // module only when a QML file of the app imports it.
    Controls.ToolTip.text: button.text
    Controls.ToolTip.visible: button.hovered
}
