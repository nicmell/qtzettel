pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// The open note, in view mode.
Page {
    id: pane

    required property Workspace workspace
    required property AppConfiguration configuration
    required property bool showsBackButton
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal backRequested
    // NOTE-03: phase 5 opens edit mode.
    signal editRequested
    signal failed(message: string)
    signal notified(message: string)

    // VIEW-07
    function openFind() {
        findBar.visible = true;
        findField.selectAll();
        findField.forceActiveFocus();
    }

    function closeFind() {
        findBar.visible = false;
    }

    objectName: "notePane"

    header: ToolBar {
        contentHeight: backButton.implicitHeight

        RowLayout {
            anchors.fill: parent

            ToolButton {
                id: backButton
                objectName: "backButton"
                visible: pane.showsBackButton
                display: AbstractButton.IconOnly
                text: qsTr("Back")
                icon.source: "icons/arrow-left.svg"
                onClicked: pane.backRequested()
            }

            Label {
                objectName: "noteTitle"
                variant: Label.Heading5
                elide: Label.ElideRight
                text: pane.workspace.noteTitle
                textFormat: Text.PlainText
                Layout.fillWidth: true
            }

            BarButton {
                objectName: "findButton"
                enabled: pane.workspace.notePath !== ""
                text: qsTr("Find in the note")
                icon.source: "icons/magnifying-glass.svg"
                onClicked: pane.openFind()
            }
        }
    }

    Shortcut {
        sequences: [StandardKey.Find]
        enabled: pane.workspace.notePath !== ""
        onActivated: pane.openFind()
    }

    ColumnLayout {
        anchors.fill: parent
        visible: pane.workspace.notePath !== ""
        spacing: 0

        ToolBar {
            id: findBar

            objectName: "findBar"
            visible: false
            Layout.fillWidth: true

            RowLayout {
                anchors.fill: parent
                spacing: pane.maps.spacing.margin.marginXXS

                TextField {
                    id: findField

                    objectName: "findField"
                    placeholderText: qsTr("Find in the note")
                    Layout.fillWidth: true
                    onAccepted: markdown.findNext()
                    Keys.onEscapePressed: pane.closeFind()
                }

                Label {
                    visible: findField.text !== ""
                    variant: Label.BodySmall
                    text: markdown.matchCount > 0 ? qsTr("%1 of %2").arg(markdown.currentMatch + 1).arg(markdown.matchCount) : qsTr("No match")
                    color: pane.maps.colors.text.colorTextSecondary
                }

                BarButton {
                    enabled: markdown.matchCount > 0
                    text: qsTr("Previous match")
                    icon.source: "icons/caret-up.svg"
                    onClicked: markdown.findPrevious()
                }

                BarButton {
                    objectName: "nextMatchButton"
                    enabled: markdown.matchCount > 0
                    text: qsTr("Next match")
                    icon.source: "icons/caret-down.svg"
                    onClicked: markdown.findNext()
                }

                BarButton {
                    text: qsTr("End the search")
                    icon.source: "icons/x.svg"
                    onClicked: pane.closeFind()
                }
            }
        }

        MarkdownView {
            id: markdown

            workspace: pane.workspace
            configuration: pane.configuration
            findText: findBar.visible ? findField.text : ""
            Layout.fillWidth: true
            Layout.fillHeight: true
            onEditRequested: pane.editRequested()
            onFailed: message => pane.failed(message)
            onNotified: message => pane.notified(message)
        }
    }

    Label {
        anchors.centerIn: parent
        visible: pane.workspace.notePath === ""
        text: qsTr("No note is open")
        color: pane.maps.colors.text.colorTextSecondary
    }

    component BarButton: ToolButton {
        display: AbstractButton.IconOnly
        ToolTip.text: text
        ToolTip.visible: hovered
    }
}
