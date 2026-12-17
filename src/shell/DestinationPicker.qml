pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// NAV-04 and NAV-14: picks a repository and a folder, and copies or moves
// notes and folders there. It leaves out the folders that go.
AdaptiveDialog {
    id: picker

    required property Workspace workspace
    property list<string> paths
    property bool moving

    signal failed(message: string)

    objectName: "destinationPicker"
    title: picker.moving ? qsTr("Move to") : qsTr("Copy to")
    acceptText: picker.moving ? qsTr("Move") : qsTr("Copy")
    acceptEnabled: folders.currentIndex >= 0 && folders.currentIndex < folders.count
    onOpenedChanged: {
        if (picker.opened) {
            repositoryBox.currentIndex = repositoryBox.indexOfValue(picker.workspace.repositoryId);
            destinations.repositoryId = picker.workspace.repositoryId;
            folders.currentIndex = 0;
        }
    }
    onAccepted: {
        const folder = destinations.folderAt(folders.currentIndex);
        if (picker.moving)
            destinations.moveTo(folder);
        else
            destinations.copyTo(folder);
    }

    ComboBox {
        id: repositoryBox

        objectName: "destinationRepository"
        textRole: "title"
        valueRole: "repositoryId"
        model: RepositoryListModel {
            workspace: picker.workspace
        }
        Layout.fillWidth: true
        onActivated: {
            destinations.repositoryId = repositoryBox.currentValue;
            folders.currentIndex = 0;
        }

        delegate: ItemDelegate {
            id: choice

            required property int index
            required property string title

            width: ListView.view.width
            text: choice.title
            highlighted: repositoryBox.highlightedIndex === choice.index

            contentItem: Label {
                text: choice.title
                textFormat: Text.PlainText
                elide: Text.ElideRight
            }
        }
    }

    ListView {
        id: folders

        objectName: "destinationFolders"
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Layout.fillWidth: true
        Layout.preferredHeight: picker.maps.size.control.controlHeight * 7
        model: DestinationModel {
            id: destinations

            workspace: picker.workspace
            paths: picker.paths
            onFailed: message => picker.failed(message)
        }

        delegate: ItemDelegate {
            id: folder

            required property int index
            required property string name
            required property int depth

            width: ListView.view.width
            leftPadding: folder.horizontalPadding + folder.depth * picker.maps.size.control.controlHeightSM
            highlighted: folder.ListView.isCurrentItem
            onClicked: folders.currentIndex = folder.index

            contentItem: RowLayout {
                spacing: folder.spacing

                Icon {
                    source: "icons/folder.svg"
                }

                Label {
                    text: folder.name
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        ScrollBar.vertical: ScrollBar {}
    }
}
