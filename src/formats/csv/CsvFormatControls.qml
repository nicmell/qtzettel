pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// The five parts of the format of the open table, in a row for the format bar
// or in a column for its sheet. Each change goes to the session at once.
GridLayout {
    id: controls

    required property CsvSession session
    property bool vertical
    readonly property MapTokens maps: Theme.maps as MapTokens
    // The width of the controls in a row, also while the row does not show.
    readonly property real rowWidth: encodingBox.implicitWidth + separatorBox.implicitWidth + quotesBox.implicitWidth + decimalBox.implicitWidth + headerSwitch.implicitWidth + 4 * controls.columnSpacing

    columns: controls.vertical ? 1 : 5
    columnSpacing: controls.maps.spacing.margin.marginXS
    rowSpacing: controls.maps.spacing.margin.marginXS
    enabled: !controls.session.changingFormat

    ComboBox {
        id: encodingBox

        objectName: "csvEncodingBox"
        textRole: "text"
        valueRole: "value"
        model: controls.session.encodings
        currentIndex: count > 0 ? indexOfValue(controls.session.encoding) : -1
        Layout.fillWidth: controls.vertical
        onActivated: controls.session.encoding = currentValue
    }

    ComboBox {
        id: separatorBox

        objectName: "csvSeparatorBox"
        textRole: "text"
        valueRole: "value"
        model: controls.session.separators
        currentIndex: count > 0 ? indexOfValue(controls.session.separator) : -1
        Layout.fillWidth: controls.vertical
        onActivated: controls.session.separator = currentValue
    }

    ComboBox {
        id: quotesBox

        objectName: "csvQuotesBox"
        textRole: "text"
        valueRole: "value"
        model: controls.session.quoteStyles
        currentIndex: count > 0 ? indexOfValue(controls.session.quotes) : -1
        Layout.fillWidth: controls.vertical
        onActivated: controls.session.quotes = currentValue
    }

    ComboBox {
        id: decimalBox

        objectName: "csvDecimalBox"
        textRole: "text"
        valueRole: "value"
        model: controls.session.decimalSigns
        currentIndex: count > 0 ? indexOfValue(controls.session.decimal) : -1
        Layout.fillWidth: controls.vertical
        onActivated: controls.session.decimal = currentValue
    }

    Switch {
        id: headerSwitch

        objectName: "csvHeaderSwitch"
        text: qsTr("Header")
        checked: controls.session.header
        onToggled: controls.session.header = headerSwitch.checked
    }
}
