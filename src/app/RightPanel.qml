pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// NAV-26: the outline, the backlinks and the tags of the open note, in tabs.
// The column and the drawer of the window show the same panel, so its tab
// stays.
Item {
    id: panel

    required property Workspace workspace
    required property NoteSession session
    readonly property MapTokens maps: Theme.maps as MapTokens

    // NAV-27: a line of the open note to show.
    signal lineRequested(line: int)
    // A tap on a backlink opened its note.
    signal navigated
    signal failed(message: string)

    objectName: "rightPanel"

    OpenNote {
        id: openNote

        session: panel.session
        onFailed: message => panel.failed(message)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TabBar {
            id: tabs

            objectName: "rightPanelTabs"
            Layout.fillWidth: true

            TabButton {
                objectName: "outlineTab"
                text: qsTr("Outline")
            }

            TabButton {
                objectName: "backlinksTab"
                text: qsTr("Backlinks")
            }

            TabButton {
                objectName: "tagsTab"
                text: qsTr("Tags")
            }
        }

        StackLayout {
            currentIndex: tabs.currentIndex
            Layout.fillWidth: true
            Layout.fillHeight: true

            PanelList {
                objectName: "outlineList"
                emptyText: qsTr("No headings")
                model: OutlineModel {
                    session: panel.session
                }

                delegate: ItemDelegate {
                    id: headingRow

                    required property string title
                    required property int level
                    required property int line

                    width: ListView.view.width
                    leftPadding: panel.maps.spacing.padding.paddingBase + (headingRow.level - 1) * panel.maps.spacing.padding.paddingBase
                    text: headingRow.title
                    onClicked: panel.lineRequested(headingRow.line)

                    contentItem: Label {
                        text: headingRow.title
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                }
            }

            PanelList {
                objectName: "backlinksList"
                emptyText: qsTr("No backlinks")
                model: BacklinkModel {
                    id: backlinks

                    workspace: panel.workspace
                    onFailed: message => panel.failed(message)
                }

                delegate: ItemDelegate {
                    id: backlinkRow

                    required property int index
                    required property string title

                    width: ListView.view.width
                    horizontalPadding: panel.maps.spacing.padding.paddingBase
                    text: backlinkRow.title
                    onClicked: {
                        backlinks.open(backlinkRow.index);
                        panel.navigated();
                    }

                    contentItem: Label {
                        text: backlinkRow.title
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                }
            }

            PanelList {
                objectName: "tagsList"
                emptyText: qsTr("No tags")
                model: openNote.tags

                delegate: ItemDelegate {
                    id: tagRow

                    required property string modelData

                    width: ListView.view.width
                    horizontalPadding: panel.maps.spacing.padding.paddingBase
                    text: tagRow.modelData
                    // TAG-09
                    onClicked: openNote.searchTag(tagRow.modelData)

                    contentItem: Label {
                        text: "#" + tagRow.modelData
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }

    component PanelList: ListView {
        id: list

        property string emptyText

        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Label {
            objectName: list.objectName + "Empty"
            anchors.centerIn: parent
            visible: list.count === 0
            text: list.emptyText
            color: panel.maps.colors.text.colorTextSecondary
        }

        ScrollBar.vertical: ScrollBar {}
    }
}
