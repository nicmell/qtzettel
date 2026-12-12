pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// NOTE-02: the open note in edit mode, as its Markdown source.
Item {
    id: noteEditor

    required property Workspace workspace
    required property AppConfiguration configuration
    // True in edit mode.
    property alias active: controller.active
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property real margin: noteEditor.width >= 600 ? noteEditor.maps.spacing.padding.paddingLG : noteEditor.maps.spacing.padding.paddingBase
    // The state of the last save, as the header shows it.
    readonly property string saveState: {
        switch (controller.state) {
        case EditorController.State.Changed:
            return qsTr("Edited");
        case EditorController.State.Saving:
            return qsTr("Saving");
        case EditorController.State.Conflict:
            return qsTr("Conflict");
        case EditorController.State.Error:
            return qsTr("Not saved");
        default:
            return qsTr("Saved");
        }
    }

    signal failed(message: string)

    // EDIT-04
    function leave() {
        controller.leave();
    }

    // The first source line that shows.
    function topLine(): int {
        return controller.lineAt(sourceText.positionAt(0, flick.contentY));
    }

    // Puts `line` at the top of the editor.
    function showLine(line: int) {
        const top = sourceText.positionToRectangle(controller.positionOfLine(line)).y - sourceText.topPadding;
        flick.contentY = Math.max(0, Math.min(top, flick.contentHeight - flick.height));
    }

    objectName: "noteEditor"

    EditorController {
        id: controller

        workspace: noteEditor.workspace
        configuration: noteEditor.configuration
        editor: sourceText
        onFailed: message => noteEditor.failed(message)
    }

    MarkdownHighlighter {
        textDocument: sourceText.textDocument
        coloring: noteEditor.configuration.coloring
        linkColor: noteEditor.maps.colors.colorLink
        strongColor: noteEditor.maps.colors.primary.colorPrimaryText
        emphasisColor: noteEditor.maps.colors.secondary.colorSecondaryText
        codeColor: noteEditor.maps.colors.border.colorFillTertiary
        secondaryColor: noteEditor.maps.colors.text.colorTextSecondary
        errorColor: noteEditor.maps.colors.status.colorError
        markColor: noteEditor.maps.colors.status.colorWarning
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // NOTE-20
        Rectangle {
            objectName: "conflictBanner"
            visible: controller.state === EditorController.State.Conflict
            color: noteEditor.maps.colors.status.colorWarningBg
            implicitHeight: conflictRow.implicitHeight + 2 * noteEditor.maps.spacing.padding.paddingSM
            Layout.fillWidth: true

            RowLayout {
                id: conflictRow

                anchors.fill: parent
                anchors.margins: noteEditor.maps.spacing.padding.paddingSM
                spacing: noteEditor.maps.spacing.margin.marginSM

                ColumnLayout {
                    spacing: noteEditor.maps.spacing.margin.marginXXS
                    Layout.fillWidth: true

                    Label {
                        text: qsTr("Saved as a conflict copy")
                        font.bold: true
                        Layout.fillWidth: true
                    }

                    Label {
                        variant: Label.BodySmall
                        text: qsTr("Another app changed this note. Your text is in the file %1.").arg(controller.conflictCopy)
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }

                Button {
                    objectName: "openCopyButton"
                    text: qsTr("Open copy")
                    onClicked: controller.openCopy()
                }
            }
        }

        Label {
            objectName: "editorNotice"
            visible: controller.notice !== ""
            variant: Label.BodySmall
            text: controller.notice
            wrapMode: Text.Wrap
            color: noteEditor.maps.colors.text.colorTextSecondary
            leftPadding: noteEditor.margin
            rightPadding: noteEditor.margin
            topPadding: noteEditor.maps.spacing.padding.paddingSM
            Layout.fillWidth: true
        }

        Flickable {
            id: flick

            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Layout.fillWidth: true
            Layout.fillHeight: true

            TextArea.flickable: TextArea {
                id: sourceText

                objectName: "editorText"
                textFormat: TextEdit.PlainText
                wrapMode: noteEditor.configuration.lineWrap ? TextEdit.Wrap : TextEdit.NoWrap
                readOnly: controller.readOnly
                selectByMouse: true
                persistentSelection: true
                font.family: controller.font.family
                leftPadding: noteEditor.margin
                rightPadding: noteEditor.margin
                topPadding: noteEditor.margin
                bottomPadding: noteEditor.margin
                background: null
            }

            ScrollBar.vertical: ScrollBar {}
            ScrollBar.horizontal: ScrollBar {}
        }
    }
}
