pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// The form of a repository: its title, its properties, the keys of REPO-13
// and the bin expiry. The fields reach the repository on Save.
Page {
    id: form

    required property Workspace workspace
    // Empty for a new repository.
    required property string repositoryId
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal closeRequested
    // REPO-01: the user chose the kind "Git clone" for the new repository.
    signal cloneRequested(title: string)
    // GH-04: the user asked for a repository of GitHub to clone.
    signal gitHubRequested

    // Copies the settings that the editor read into the fields, one time.
    function fill() {
        titleField.text = editor.title;
        defaultTextArea.text = editor.defaultText;
        dateFormatField.text = editor.dateFormat;
        extensionField.text = editor.extension;
        titleSourceBox.currentIndex = titleSourceBox.indexOfValue(editor.titleSource);
        binExpiryBox.value = editor.binExpiryDays;
        uidRegexField.text = editor.uidRegex;
        excludedPathsArea.text = editor.excludedPaths;
        excludedTagsArea.text = editor.excludedTags;
    }

    function save() {
        if (kindBox.currentIndex === 1) {
            form.cloneRequested(titleField.text);
            form.closeRequested();
            return;
        }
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
    Component.onCompleted: form.fill()

    RepositoryEditor {
        id: editor

        workspace: form.workspace
        repositoryId: form.repositoryId
        onLoaded: form.fill()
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

            FieldLabel {
                visible: form.repositoryId === ""
                text: qsTr("Kind")
            }

            ComboBox {
                id: kindBox

                objectName: "repositoryKind"
                visible: form.repositoryId === ""
                model: [qsTr("Private"), qsTr("Git clone")]
                Layout.fillWidth: true
            }

            Button {
                objectName: "chooseFromGitHub"
                visible: form.repositoryId === "" && kindBox.currentIndex === 1
                text: qsTr("Choose from GitHub")
                onClicked: {
                    form.gitHubRequested();
                    form.closeRequested();
                }
            }

            TextField {
                id: titleField

                objectName: "repositoryTitle"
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

                wrapMode: TextEdit.Wrap
                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Date format of new file names, empty for none")
            }

            TextField {
                id: dateFormatField

                placeholderText: "yyyyMMddHHmm"
                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Extension of new notes")
            }

            TextField {
                id: extensionField

                objectName: "repositoryExtension"
                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Title of a note")
            }

            ComboBox {
                id: titleSourceBox

                textRole: "text"
                valueRole: "value"
                model: [
                    {
                        value: RepositoryEnums.TitleSource.Default,
                        text: qsTr("The title key, else the first heading")
                    },
                    {
                        value: RepositoryEnums.TitleSource.Frontmatter,
                        text: qsTr("The title key")
                    },
                    {
                        value: RepositoryEnums.TitleSource.FirstHeading,
                        text: qsTr("The first heading")
                    },
                    {
                        value: RepositoryEnums.TitleSource.FileName,
                        text: qsTr("The file name")
                    },
                    {
                        value: RepositoryEnums.TitleSource.FirstLine,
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
            }

            FieldLabel {
                text: qsTr("Pattern of the note ID in the file name (uid_regex)")
            }

            TextField {
                id: uidRegexField

                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Excluded paths, one pattern on each line")
            }

            TextArea {
                id: excludedPathsArea

                objectName: "excludedPaths"
                placeholderText: "/Archive/*"
                Layout.fillWidth: true
            }

            FieldLabel {
                text: qsTr("Excluded tags, one on each line")
            }

            TextArea {
                id: excludedTagsArea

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
