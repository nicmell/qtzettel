pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// REPO-01, REPO-02 and REPO-05: the repositories in their order. A click on
// "New repository" opens the form, and a right click or a long press makes one
// at once.
Page {
    id: page

    required property Workspace workspace
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal closeRequested
    // An empty ID asks for a new repository.
    signal formRequested(id: string)
    signal failed(message: string)

    objectName: "repositoriesPage"

    header: ToolBar {
        contentHeight: newButton.implicitHeight

        RowLayout {
            anchors.fill: parent

            ToolButton {
                display: AbstractButton.IconOnly
                text: qsTr("Back")
                icon.source: "icons/arrow-left.svg"
                onClicked: page.closeRequested()
            }

            Label {
                variant: Label.Heading5
                elide: Label.ElideRight
                text: qsTr("Repositories")
                Layout.fillWidth: true
            }

            Button {
                id: newButton

                objectName: "newRepositoryButton"
                role: Button.Accent
                text: qsTr("New repository")
                icon.source: "icons/plus.svg"
                onClicked: page.formRequested("")
                onPressAndHold: repositories.createAtOnce()

                TapHandler {
                    acceptedButtons: Qt.RightButton
                    // Touch taps reach a handler of any button.
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onTapped: repositories.createAtOnce()
                }
            }
        }
    }

    ListView {
        id: list

        objectName: "repositoryList"
        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: RepositoryListModel {
            id: repositories

            workspace: page.workspace
            onFailed: message => page.failed(message)
        }

        delegate: ItemDelegate {
            id: row

            required property int index
            required property string repositoryId
            required property string title
            required property bool hidden
            required property bool current

            objectName: "repositoryRow"
            width: ListView.view.width
            text: row.title
            onClicked: page.formRequested(row.repositoryId)

            contentItem: RowLayout {
                spacing: row.spacing

                Label {
                    text: row.title
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.weight: row.current ? page.maps.typography.fontWeightStrong : Font.Normal
                    Layout.fillWidth: true
                }

                Badge {
                    visible: row.hidden
                    text: qsTr("Hidden")
                }

                IconButton {
                    enabled: row.index > 0
                    text: qsTr("Move up")
                    icon.source: "icons/arrow-up.svg"
                    onClicked: repositories.moveUp(row.index)
                }

                IconButton {
                    enabled: row.index < list.count - 1
                    text: qsTr("Move down")
                    icon.source: "icons/arrow-down.svg"
                    onClicked: repositories.moveDown(row.index)
                }

                IconButton {
                    text: row.hidden ? qsTr("Show in the switcher") : qsTr("Hide from the switcher")
                    icon.source: row.hidden ? "icons/eye-slash.svg" : "icons/eye.svg"
                    onClicked: repositories.setHidden(row.index, !row.hidden)
                }

                // D2
                IconButton {
                    visible: Qt.platform.os !== "android" // qmllint disable compiler
                    text: qsTr("Show in Finder")
                    icon.source: "icons/folder-open.svg"
                    onClicked: repositories.showFolder(row.index)
                }
            }
        }

        ScrollBar.vertical: ScrollBar {}
    }
}
