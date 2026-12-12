pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// The frame of a dialog of the app: a modal Dialog in a window from 600 px
// wide, and a BottomSheet in a narrower one. The content goes in the default
// property, in a column.
Item {
    id: frame

    property string title
    property string acceptText: qsTr("OK")
    property int acceptRole: Button.Accent
    property bool acceptEnabled: true
    default property alias content: body.data
    readonly property bool narrow: frame.Window.width < 600
    // The container that open() chose, kept until the next open.
    property bool inSheet
    readonly property bool opened: dialog.opened || sheet.opened
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal accepted
    signal rejected

    onAcceptTextChanged: frame.showAcceptState()
    onAcceptRoleChanged: frame.showAcceptState()
    onAcceptEnabledChanged: frame.showAcceptState()

    function open() {
        frame.inSheet = frame.narrow;
        if (frame.inSheet)
            sheet.open();
        else
            dialog.open();
    }

    function close() {
        dialog.close();
        sheet.close();
    }

    // The accept button of the Dialog follows acceptText, acceptRole and
    // acceptEnabled.
    function showAcceptState() {
        const acceptButton = dialog.standardButton(Dialog.Ok) as Button;
        if (!acceptButton)
            return;
        acceptButton.text = frame.acceptText;
        acceptButton.role = frame.acceptRole; // qmllint disable compiler
        acceptButton.enabled = frame.acceptEnabled; // qmllint disable compiler
    }

    // For the Enter key of a field.
    function accept() {
        if (!frame.acceptEnabled)
            return;
        frame.close();
        frame.accepted();
    }

    ColumnLayout {
        id: body

        parent: frame.inSheet ? sheetBody : dialog.contentItem
        width: parent?.width ?? 0
        spacing: frame.maps.spacing.margin.marginSM
    }

    Dialog {
        id: dialog

        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        focus: true
        title: frame.title
        standardButtons: Dialog.Cancel | Dialog.Ok
        onAboutToShow: frame.showAcceptState()
        onAccepted: frame.accepted()
        onRejected: frame.rejected()

        contentItem: Item {
            implicitWidth: body.implicitWidth
            implicitHeight: body.implicitHeight
        }
    }

    BottomSheet {
        id: sheet

        Column {
            width: sheet.availableWidth
            spacing: frame.maps.spacing.margin.marginSM

            Label {
                width: parent.width
                wrapMode: Text.Wrap
                variant: Label.Heading5
                text: frame.title
                textFormat: Text.PlainText
            }

            Item {
                id: sheetBody

                width: parent.width
                implicitHeight: body.implicitHeight
            }

            RowLayout {
                width: parent.width
                spacing: frame.maps.spacing.margin.marginXS

                Button {
                    text: qsTr("Cancel")
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    onClicked: {
                        sheet.close();
                        frame.rejected();
                    }
                }

                Button {
                    objectName: "sheetAcceptButton"
                    text: frame.acceptText
                    role: frame.acceptRole
                    enabled: frame.acceptEnabled
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    onClicked: frame.accept()
                }
            }
        }
    }
}
