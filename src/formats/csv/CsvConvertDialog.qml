pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// "Convert…": the format and the name of a copy of the table. The file stays
// as it is.
AdaptiveDialog {
    id: dialog

    required property CsvSession session
    readonly property alias name: nameField.text

    // The values of the session when the dialog opens.
    function reset() {
        const start = dialog.session.convertedFormat;
        encodingBox.currentIndex = encodingBox.indexOfValue(start.encoding);
        separatorBox.currentIndex = separatorBox.indexOfValue(start.separator);
        quotesBox.currentIndex = quotesBox.indexOfValue(start.quotes);
        decimalBox.currentIndex = decimalBox.indexOfValue(start.decimal);
        headerSwitch.checked = start.header;
        nameField.text = dialog.session.convertedName;
    }

    objectName: "csvConvertDialog"
    title: qsTr("Convert")
    acceptText: qsTr("Convert")
    acceptEnabled: nameField.text.trim() !== ""
    onOpenedChanged: {
        if (dialog.opened) {
            dialog.reset();
            nameField.forceActiveFocus();
        }
    }

    TextField {
        id: nameField

        objectName: "csvConvertName"
        Layout.fillWidth: true
        onAccepted: dialog.accept()
    }

    ComboBox {
        id: encodingBox

        objectName: "csvConvertEncodingBox"
        textRole: "text"
        valueRole: "value"
        model: dialog.session.encodings
        Layout.fillWidth: true
    }

    ComboBox {
        id: separatorBox

        objectName: "csvConvertSeparatorBox"
        textRole: "text"
        valueRole: "value"
        model: dialog.session.separators
        Layout.fillWidth: true
    }

    ComboBox {
        id: quotesBox

        objectName: "csvConvertQuotesBox"
        textRole: "text"
        valueRole: "value"
        model: dialog.session.quoteStyles
        Layout.fillWidth: true
    }

    ComboBox {
        id: decimalBox

        objectName: "csvConvertDecimalBox"
        textRole: "text"
        valueRole: "value"
        model: dialog.session.decimalSigns
        Layout.fillWidth: true
    }

    Switch {
        id: headerSwitch

        objectName: "csvConvertHeaderSwitch"
        text: qsTr("Header")
    }

    // The format of the copy, for CsvSession.convert().
    function chosenFormat(): var {
        return {
            encoding: encodingBox.currentValue,
            separator: separatorBox.currentValue,
            quotes: quotesBox.currentValue,
            decimal: decimalBox.currentValue,
            header: headerSwitch.checked
        };
    }
}
