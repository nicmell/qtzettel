pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// SNIP-03: the text snippets, which the user adds, edits and deletes.
Page {
    id: page

    required property Workspace workspace
    readonly property MapTokens maps: Theme.maps as MapTokens
    // The row that the form edits, or -1 for a new snippet.
    property int editedRow: -1

    signal closeRequested
    signal failed(message: string)

    function edit(row: int, name: string, expansion: string) {
        page.editedRow = row;
        nameField.text = name;
        expansionField.text = expansion;
        form.open();
    }

    objectName: "snippetsPage"

    header: ToolBar {
        contentHeight: backButton.implicitHeight

        RowLayout {
            anchors.fill: parent

            ToolButton {
                id: backButton

                display: AbstractButton.IconOnly
                text: qsTr("Back")
                icon.source: "icons/arrow-left.svg"
                onClicked: page.closeRequested()
            }

            Label {
                variant: Label.Heading5
                elide: Label.ElideRight
                text: qsTr("Text snippets")
                Layout.fillWidth: true
            }

            ToolButton {
                objectName: "newSnippetButton"
                display: AbstractButton.IconOnly
                text: qsTr("New snippet")
                icon.source: "icons/plus.svg"
                onClicked: page.edit(-1, "", "")
            }
        }
    }

    ListView {
        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: SnippetModel {
            id: snippets

            workspace: page.workspace
            onFailed: message => page.failed(message)
        }
        delegate: ItemDelegate {
            id: row

            required property int index
            required property string name
            required property string expansion

            objectName: "snippetRow"
            width: ListView.view.width
            onClicked: page.edit(row.index, row.name, row.expansion)

            contentItem: RowLayout {
                ColumnLayout {
                    spacing: 0
                    Layout.fillWidth: true

                    Label {
                        text: row.name
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Label {
                        variant: Label.BodySmall
                        text: row.expansion
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: page.maps.colors.text.colorTextSecondary
                        Layout.fillWidth: true
                    }
                }

                ToolButton {
                    display: AbstractButton.IconOnly
                    text: qsTr("Delete %1").arg(row.name)
                    icon.source: "icons/trash.svg"
                    onClicked: snippets.remove(row.index)
                }
            }
        }

        ScrollBar.vertical: ScrollBar {}
    }

    AdaptiveDialog {
        id: form

        objectName: "snippetForm"
        title: page.editedRow < 0 ? qsTr("New snippet") : qsTr("Edit snippet")
        acceptText: qsTr("Save")
        acceptEnabled: nameField.text.trim() !== ""
        onAccepted: {
            if (page.editedRow < 0)
                snippets.add(nameField.text, expansionField.text);
            else
                snippets.change(page.editedRow, nameField.text, expansionField.text);
        }

        TextField {
            id: nameField

            objectName: "snippetName"
            placeholderText: qsTr("Name")
            Layout.fillWidth: true
        }

        TextArea {
            id: expansionField

            objectName: "snippetExpansion"
            placeholderText: qsTr("Text, with dates such as $$yyyy-MM-dd$$ and $uuid$")
            wrapMode: TextEdit.Wrap
            Layout.fillWidth: true
            Layout.preferredHeight: 120
        }
    }
}
