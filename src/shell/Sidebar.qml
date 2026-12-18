pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// NAV-22: the repository switcher, the recent and bookmarked notes, the
// attributes, the entries of the pages and the sync.
Item {
    id: sidebar

    required property Workspace workspace
    required property AppConfiguration configuration
    required property SyncController sync
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal repositoriesRequested
    signal settingsRequested
    signal binRequested
    signal syncRequested
    // The sidebar opened a note or another repository.
    signal navigated
    signal failed(message: string)

    objectName: "sidebar"

    SyncActions {
        id: actions

        controller: sidebar.sync
    }

    RepositoryListModel {
        id: switcherModel

        workspace: sidebar.workspace
        includesHidden: false
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // REPO-05: an icon, the title and a chevron.
        ItemDelegate {
            id: switcher

            objectName: "repositorySwitcher"
            focusPolicy: Qt.TabFocus
            text: sidebar.workspace.repositoryTitle
            Layout.fillWidth: true
            Layout.topMargin: sidebar.maps.spacing.padding.paddingXS
            onClicked: switcherPopup.open()

            contentItem: RowLayout {
                spacing: switcher.spacing

                Icon {
                    source: "icons/books.svg"
                }

                Label {
                    text: switcher.text
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.weight: sidebar.maps.typography.fontWeightStrong
                    Layout.fillWidth: true
                }

                Icon {
                    source: "icons/caret-up-down.svg"
                }
            }

            Popup {
                id: switcherPopup

                y: switcher.height
                width: switcher.width
                padding: sidebar.maps.spacing.padding.paddingXXS

                ListView {
                    implicitHeight: contentHeight
                    width: parent.width
                    model: switcherModel

                    delegate: ItemDelegate {
                        id: choice

                        required property int index
                        required property string title
                        required property bool current

                        objectName: "switcherRow"
                        width: ListView.view.width
                        text: choice.title
                        highlighted: choice.current
                        onClicked: {
                            switcherModel.open(choice.index);
                            sidebar.navigated();
                            switcherPopup.close();
                        }

                        contentItem: Label {
                            text: choice.title
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }

        Flickable {
            clip: true
            contentHeight: sections.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Layout.fillWidth: true
            Layout.fillHeight: true

            Column {
                id: sections

                width: parent.width

                SectionLabel {
                    visible: recentRows.count > 0
                    text: qsTr("Recent")
                }

                Repeater {
                    id: recentRows

                    model: RecentNotesModel {
                        id: recent

                        workspace: sidebar.workspace
                        onFailed: message => sidebar.failed(message)
                    }

                    NoteLink {
                        id: recentRow

                        objectName: "recentRow"
                        onClicked: {
                            recent.open(recentRow.index);
                            sidebar.navigated();
                        }
                    }
                }

                SectionLabel {
                    visible: bookmarkRows.count > 0
                    text: qsTr("Bookmarks")
                }

                Repeater {
                    id: bookmarkRows

                    model: BookmarkModel {
                        id: bookmarks

                        workspace: sidebar.workspace
                        onFailed: message => sidebar.failed(message)
                    }

                    NoteLink {
                        id: bookmarkRow

                        objectName: "bookmarkRow"
                        onClicked: {
                            bookmarks.open(bookmarkRow.index);
                            sidebar.navigated();
                        }
                    }
                }

                Repeater {
                    model: AttributeModel {
                        id: attributes

                        workspace: sidebar.workspace
                        configuration: sidebar.configuration
                        onFailed: message => sidebar.failed(message)
                    }

                    Column {
                        id: attribute

                        required property int index
                        required property string group
                        required property string name
                        required property int count
                        required property bool firstInGroup

                        width: sections.width

                        SectionLabel {
                            objectName: "attributeGroup"
                            visible: attribute.firstInGroup
                            text: attribute.group
                        }

                        ItemDelegate {
                            id: attributeRow

                            readonly property string group: attribute.group
                            readonly property string name: attribute.name
                            readonly property int count: attribute.count

                            objectName: "attributeRow"
                            focusPolicy: Qt.TabFocus
                            width: parent.width
                            horizontalPadding: sidebar.maps.spacing.padding.paddingBase
                            text: attribute.name
                            onClicked: attributes.search(attribute.index)

                            contentItem: RowLayout {
                                spacing: attributeRow.spacing

                                Label {
                                    text: attribute.name
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Label {
                                    visible: attribute.count >= 0
                                    variant: Label.BodySmall
                                    text: attribute.count
                                    color: sidebar.maps.colors.text.colorTextSecondary
                                }
                            }
                        }
                    }
                }
            }
        }

        MenuSeparator {
            Layout.fillWidth: true
        }

        Entry {
            objectName: "repositoriesEntry"
            text: qsTr("Repositories")
            icon.source: "icons/archive.svg"
            onClicked: sidebar.repositoriesRequested()
        }

        Entry {
            objectName: "settingsEntry"
            text: qsTr("Settings")
            icon.source: "icons/gear.svg"
            onClicked: sidebar.settingsRequested()
        }

        Entry {
            objectName: "binEntry"
            text: qsTr("Recycle bin")
            icon.source: "icons/trash.svg"
            onClicked: sidebar.binRequested()
        }

        Entry {
            objectName: "syncEntry"
            text: qsTr("Sync")
            icon.source: "icons/arrows-clockwise.svg"
            onClicked: sidebar.syncRequested()
        }

        // PDF-11
        Label {
            objectName: "readingLine"
            visible: sidebar.workspace.pendingFiles > 0
            variant: Label.BodySmall
            text: sidebar.workspace.pendingFiles === 1 ? qsTr("Reading 1 file…") : qsTr("Reading %1 files…").arg(sidebar.workspace.pendingFiles)
            elide: Text.ElideRight
            color: sidebar.maps.colors.text.colorTextSecondary
            Layout.fillWidth: true
            Layout.leftMargin: sidebar.maps.spacing.padding.paddingSM
            Layout.rightMargin: sidebar.maps.spacing.padding.paddingSM
        }

        // SYNC-04
        RowLayout {
            spacing: sidebar.maps.spacing.margin.marginXS
            Layout.margins: sidebar.maps.spacing.padding.paddingSM

            Label {
                objectName: "syncStatusLine"
                variant: Label.BodySmall
                text: sidebar.sync.status
                textFormat: Text.PlainText
                maximumLineCount: 1
                elide: Text.ElideRight
                color: sidebar.maps.colors.text.colorTextSecondary
                Layout.fillWidth: true
            }

            Button {
                objectName: "syncButton"
                enabled: sidebar.sync.configured && sidebar.sync.state !== SyncController.State.Queued && sidebar.sync.state !== SyncController.State.Running
                text: qsTr("Sync now")
                icon.source: "icons/arrows-clockwise.svg"
                onClicked: actions.syncNow()
            }
        }
    }

    component SectionLabel: Label {
        width: parent?.width ?? 0
        leftPadding: sidebar.maps.spacing.padding.paddingBase
        rightPadding: sidebar.maps.spacing.padding.paddingBase
        topPadding: sidebar.maps.spacing.padding.paddingSM
        bottomPadding: sidebar.maps.spacing.padding.paddingXXS
        variant: Label.BodySmall
        font.weight: sidebar.maps.typography.fontWeightStrong
        font.capitalization: Font.AllUppercase
        textFormat: Text.PlainText
        color: sidebar.maps.colors.text.colorTextTertiary
        elide: Text.ElideRight
    }

    component NoteLink: ItemDelegate {
        id: link

        required property int index
        required property string title

        width: parent?.width ?? 0
        focusPolicy: Qt.TabFocus
        horizontalPadding: sidebar.maps.spacing.padding.paddingBase
        text: link.title

        contentItem: Label {
            text: link.title
            textFormat: Text.PlainText
            elide: Text.ElideRight
        }
    }

    component Entry: ItemDelegate {
        focusPolicy: Qt.TabFocus
        horizontalPadding: sidebar.maps.spacing.padding.paddingBase
        Layout.fillWidth: true
    }
}
