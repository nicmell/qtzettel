pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// The configuration items of the app, in sections, and the start of REPO-06.
Page {
    id: page

    required property Workspace workspace
    required property AppConfiguration configuration
    required property FormatViews formats
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property int columns: page.width < 600 ? 1 : 2

    signal closeRequested
    // A page of a format, such as SNIP-03.
    signal pageRequested(source: url)
    // GH-01
    signal gitHubRequested
    signal keysRequested

    function withoutKey(removed: string): list<string> {
        const keys = page.configuration.attributeKeys;
        const kept = [];
        for (let index = 0; index < keys.length; ++index) {
            if (keys[index] !== removed)
                kept.push(keys[index]);
        }
        return kept;
    }

    objectName: "configurationPage"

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
                text: qsTr("Settings")
                Layout.fillWidth: true
            }
        }
    }

    Flickable {
        anchors.fill: parent
        clip: true
        contentHeight: items.implicitHeight + 2 * page.maps.spacing.padding.paddingLG
        boundsBehavior: Flickable.StopAtBounds

        GridLayout {
            id: items

            x: page.maps.spacing.padding.paddingLG
            y: page.maps.spacing.padding.paddingLG
            width: Math.min(parent.width - 2 * x, 640)
            columns: page.columns
            columnSpacing: page.maps.spacing.margin.marginBase
            rowSpacing: page.maps.spacing.margin.marginSM

            SectionTitle {
                text: qsTr("Notes list")
            }

            Label {
                text: qsTr("Layout")
            }

            ComboBox {
                textRole: "text"
                valueRole: "value"
                currentIndex: count > 0 ? indexOfValue(page.configuration.listLayout) : -1
                model: [
                    {
                        value: AppConfiguration.ListLayout.Normal,
                        text: qsTr("Normal")
                    },
                    {
                        value: AppConfiguration.ListLayout.Compact,
                        text: qsTr("Compact")
                    }
                ]
                Layout.fillWidth: true
                onActivated: page.configuration.listLayout = currentValue
            }

            Label {
                text: qsTr("Row text")
            }

            ComboBox {
                textRole: "text"
                valueRole: "value"
                currentIndex: count > 0 ? indexOfValue(page.configuration.rowText) : -1
                model: [
                    {
                        value: AppConfiguration.RowText.Title,
                        text: qsTr("Title")
                    },
                    {
                        value: AppConfiguration.RowText.FileName,
                        text: qsTr("File name")
                    },
                    {
                        value: AppConfiguration.RowText.TitleAndFileName,
                        text: qsTr("Title and file name")
                    }
                ]
                Layout.fillWidth: true
                onActivated: page.configuration.rowText = currentValue
            }

            Label {
                text: qsTr("Preview")
            }

            RowLayout {
                spacing: page.maps.spacing.margin.marginSM

                Switch {
                    checked: page.configuration.previewShown
                    onToggled: page.configuration.previewShown = checked
                }

                SpinBox {
                    enabled: page.configuration.previewShown
                    from: 1
                    to: page.configuration.maxPreviewLines
                    value: page.configuration.previewLines
                    onValueModified: page.configuration.previewLines = value
                }

                Label {
                    text: qsTr("lines")
                }
            }

            Label {
                text: qsTr("Sort by")
            }

            ComboBox {
                textRole: "text"
                valueRole: "value"
                currentIndex: count > 0 ? indexOfValue(page.configuration.sortKey) : -1
                model: [
                    {
                        value: AppConfiguration.SortKey.Title,
                        text: qsTr("Title")
                    },
                    {
                        value: AppConfiguration.SortKey.Modified,
                        text: qsTr("Last edit")
                    },
                    {
                        value: AppConfiguration.SortKey.Created,
                        text: qsTr("Creation")
                    },
                    {
                        value: AppConfiguration.SortKey.Words,
                        text: qsTr("Word count")
                    },
                    {
                        value: AppConfiguration.SortKey.FileName,
                        text: qsTr("File name")
                    },
                    {
                        value: AppConfiguration.SortKey.OpenCount,
                        text: qsTr("Open count")
                    }
                ]
                Layout.fillWidth: true
                onActivated: page.configuration.sortKey = currentValue
            }

            Label {
                text: qsTr("Reverse order")
            }

            Switch {
                checked: page.configuration.sortDescending
                onToggled: page.configuration.sortDescending = checked
            }

            Label {
                text: qsTr("Files of other types")
            }

            Switch {
                objectName: "otherFilesSwitch"
                checked: page.configuration.showsOtherFiles
                onToggled: page.configuration.showsOtherFiles = checked
            }

            SectionTitle {
                text: qsTr("GitHub")
            }

            Label {
                text: qsTr("Account and personal access token")
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            Button {
                objectName: "gitHubButton"
                text: qsTr("Open")
                onClicked: page.gitHubRequested()
            }

            SectionTitle {
                text: qsTr("SSH")
            }

            Label {
                text: qsTr("Keys and known hosts")
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            Button {
                objectName: "keyManagerButton"
                text: qsTr("Open")
                onClicked: page.keysRequested()
            }

            SectionTitle {
                text: qsTr("Attributes in the sidebar")
            }

            Repeater {
                model: page.configuration.attributeKeys

                RowLayout {
                    id: key

                    required property string modelData

                    Layout.columnSpan: page.columns
                    Layout.fillWidth: true

                    Label {
                        text: key.modelData
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    ToolButton {
                        display: AbstractButton.IconOnly
                        text: qsTr("Remove %1").arg(key.modelData)
                        icon.source: "icons/x.svg"
                        onClicked: page.configuration.attributeKeys = page.withoutKey(key.modelData)
                    }
                }
            }

            RowLayout {
                Layout.columnSpan: page.columns
                Layout.fillWidth: true

                TextField {
                    id: keyField

                    objectName: "attributeKeyField"
                    placeholderText: qsTr("A key of the frontmatter, such as status")
                    Layout.fillWidth: true
                    onAccepted: addButton.clicked()
                }

                Button {
                    id: addButton

                    enabled: keyField.text.trim() !== ""
                    text: qsTr("Add")
                    onClicked: {
                        page.configuration.attributeKeys = page.configuration.attributeKeys.concat([keyField.text.trim()]);
                        keyField.clear();
                    }
                }
            }

            SectionTitle {
                text: qsTr("At start, open")
            }

            StartChoice {
                checked: page.workspace.startRepositoryId === ""
                text: qsTr("The note that I opened last")
                onClicked: page.workspace.startRepositoryId = ""
            }

            Repeater {
                model: RepositoryListModel {
                    workspace: page.workspace
                }

                StartChoice {
                    id: start

                    required property string repositoryId
                    required property string title

                    objectName: "startChoice"
                    checked: page.workspace.startRepositoryId === start.repositoryId
                    text: start.title
                    onClicked: page.workspace.startRepositoryId = start.repositoryId
                }
            }

            // The section of each format, after the sections of the app.
            Repeater {
                model: page.formats.configurations

                Loader {
                    id: formatSection

                    required property url modelData
                    readonly property ConfigurationSection section: formatSection.status === Loader.Ready ? formatSection.item as ConfigurationSection : null

                    Layout.columnSpan: page.columns
                    Layout.fillWidth: true
                    Component.onCompleted: formatSection.setSource(formatSection.modelData, {
                        configuration: page.configuration,
                        columns: page.columns
                    })

                    Binding {
                        target: formatSection.section
                        property: "columns"
                        value: page.columns
                        when: formatSection.section !== null
                    }

                    Connections {
                        target: formatSection.section

                        function onPageRequested(source: url) {
                            page.pageRequested(source);
                        }
                    }
                }
            }
        }

        ScrollBar.vertical: ScrollBar {}
    }

    component SectionTitle: Label {
        variant: Label.Heading5
        Layout.columnSpan: page.columns
        Layout.topMargin: page.maps.spacing.margin.marginSM
    }

    component StartChoice: RadioButton {
        id: choice

        Layout.columnSpan: page.columns

        contentItem: Label {
            leftPadding: choice.mirrored ? 0 : choice.indicator.width + choice.spacing
            rightPadding: choice.mirrored ? choice.indicator.width + choice.spacing : 0
            verticalAlignment: Text.AlignVCenter
            text: choice.text
            textFormat: Text.PlainText
            elide: Text.ElideRight
        }
    }
}
