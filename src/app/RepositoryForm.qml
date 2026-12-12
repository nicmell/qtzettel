pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// The form of a repository: its title, its properties, the keys of REPO-13
// and the bin expiry. The fields reach the repository on Save.
Page {
    id: form

    required property Workspace workspace
    // Empty for a new repository.
    required property string repositoryId
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal closeRequested

    function save() {
        editor.title = titleField.text;
        editor.defaultText = defaultTextArea.text;
        editor.dateFormat = dateFormatField.text;
        editor.extension = extensionField.text;
        editor.titleSource = titleSourceBox.currentValue;
        editor.binExpiryDays = binExpiryBox.value;
        editor.uidRegex = uidRegexField.text;
        editor.excludedPaths = excludedPathsArea.text;
        editor.excludedTags = excludedTagsArea.text;
        errorLabel.text = "";
        editor.save();
    }

    objectName: "repositoryForm"

    RepositoryEditor {
        id: editor

        workspace: form.workspace
        repositoryId: form.repositoryId
        onSaved: form.closeRequested()
        onFailed: message => errorLabel.text = message
    }

    header: ToolBar {
        contentHeight: saveButton.implicitHeight

        RowLayout {
            anchors.fill: parent

            ToolButton {
                display: AbstractButton.IconOnly
                text: qsTr("Cancel")
                icon.source: "icons/arrow-left.svg"
                onClicked: form.closeRequested()
            }

            Label {
                variant: Label.Heading5
                elide: Label.ElideRight
                text: form.repositoryId === "" ? qsTr("New repository") : qsTr("Repository")
                Layout.fillWidth: true
            }

            Button {
                id: saveButton

                objectName: "saveRepositoryButton"
                role: Button.Accent
                enabled: titleField.text.trim() !== ""
                text: qsTr("Save")
                onClicked: form.save()
            }
        }
    }

    Flickable {
        anchors.fill: parent
        clip: true
        contentHeight: fields.implicitHeight + 2 * form.maps.spacing.padding.paddingLG
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: fields

            x: form.maps.spacing.padding.paddingLG
            y: form.maps.spacing.padding.paddingLG
            width: Math.min(parent.width - 2 * x, 640)
            spacing: form.maps.spacing.margin.marginXS

            FieldLabel {
                text: qsTr("Title")
            }

            TextField {
                id: titleField

                objectName: "repositoryTitle"
                text: editor.title
                invalid: errorLabel.text !== ""
                Layout.fillWidth: true
            }

            Label {
                id: errorLabel

                objectName: "repositoryError"
                visible: text !== ""
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                color: form.maps.colors.status.colorErrorText
                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Default text of a new note")
            }

            TextArea {
                id: defaultTextArea

                text: editor.defaultText
                wrapMode: TextEdit.Wrap
                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Date format of new file names, empty for none")
            }

            TextField {
                id: dateFormatField

                text: editor.dateFormat
                placeholderText: "yyyyMMddHHmm"
                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Extension of new notes")
            }

            TextField {
                id: extensionField

                text: editor.extension
                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Title of a note")
            }

            ComboBox {
                id: titleSourceBox

                textRole: "text"
                valueRole: "value"
                currentIndex: titleSourceBox.count > 0 ? titleSourceBox.indexOfValue(editor.titleSource) : -1
                model: [
                    {
                        value: RepositoryEditor.TitleSource.Default,
                        text: qsTr("The title key, else the first heading")
                    },
                    {
                        value: RepositoryEditor.TitleSource.Frontmatter,
                        text: qsTr("The title key")
                    },
                    {
                        value: RepositoryEditor.TitleSource.FirstHeading,
                        text: qsTr("The first heading")
                    },
                    {
                        value: RepositoryEditor.TitleSource.FileName,
                        text: qsTr("The file name")
                    },
                    {
                        value: RepositoryEditor.TitleSource.FirstLine,
                        text: qsTr("The first line")
                    }
                ]
                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Days in the recycle bin, 0 for no limit")
            }

            SpinBox {
                id: binExpiryBox

                from: 0
                to: form.workspace.maxBinExpiryDays
                value: editor.binExpiryDays
            }

            FieldLabel {
                text: qsTr("Pattern of the note ID in the file name (uid_regex)")
            }

            TextField {
                id: uidRegexField

                text: editor.uidRegex
                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Excluded paths, one pattern on each line")
            }

            TextArea {
                id: excludedPathsArea

                objectName: "excludedPaths"
                text: editor.excludedPaths
                placeholderText: "/Archive/*"
                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Excluded tags, one on each line")
            }

            TextArea {
                id: excludedTagsArea

                text: editor.excludedTags
                Layout.fillWidth: true
            }
        }

        ScrollBar.vertical: ScrollBar {}
    }

    component FieldLabel: Label {
        color: form.maps.colors.text.colorTextSecondary
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Layout.topMargin: form.maps.spacing.margin.marginXS
    }
}
