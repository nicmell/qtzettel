pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// The items of the configuration page for notes: the viewer, the editor, the
// links and the snippets.
ConfigurationSection {
    id: section

    readonly property MapTokens maps: Theme.maps as MapTokens

    columnSpacing: section.maps.spacing.margin.marginBase
    rowSpacing: section.maps.spacing.margin.marginSM

    SectionTitle {
        text: qsTr("Viewer")
    }

    // VIEW-11
    Label {
        text: qsTr("Inline math with single dollar signs")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Switch {
        objectName: "inlineMathSwitch"
        checked: section.configuration.inlineMath
        onToggled: section.configuration.inlineMath = checked
    }

    SectionTitle {
        text: qsTr("Editor")
    }

    // NOTE-02
    Label {
        text: qsTr("Open notes in edit mode")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Switch {
        objectName: "editModeSwitch"
        checked: section.configuration.opensInEditMode
        onToggled: section.configuration.opensInEditMode = checked
    }

    // EDIT-03
    Label {
        text: qsTr("Save after a pause in typing")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    RowLayout {
        spacing: section.maps.spacing.margin.marginSM

        Switch {
            objectName: "autoSaveSwitch"
            checked: section.configuration.autoSave
            onToggled: section.configuration.autoSave = checked
        }

        SpinBox {
            enabled: section.configuration.autoSave
            from: 1
            to: 60
            value: Math.round(section.configuration.autoSavePause / 1000)
            onValueModified: section.configuration.autoSavePause = value * 1000
        }

        Label {
            text: qsTr("seconds")
        }
    }

    // EDIT-01
    Label {
        text: qsTr("Cursor of an opened note")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    ComboBox {
        textRole: "text"
        valueRole: "value"
        currentIndex: count > 0 ? indexOfValue(section.configuration.firstCursor) : -1
        model: [
            {
                value: AppConfiguration.FirstCursor.LastEdit,
                text: qsTr("Last edit position")
            },
            {
                value: AppConfiguration.FirstCursor.Start,
                text: qsTr("Start of the note")
            },
            {
                value: AppConfiguration.FirstCursor.End,
                text: qsTr("End of the note")
            },
            {
                value: AppConfiguration.FirstCursor.None,
                text: qsTr("No cursor")
            }
        ]
        Layout.fillWidth: true
        onActivated: section.configuration.firstCursor = currentValue
    }

    // EDIT-06
    Label {
        text: qsTr("Wrap long lines")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Switch {
        objectName: "lineWrapSwitch"
        checked: section.configuration.lineWrap
        onToggled: section.configuration.lineWrap = checked
    }

    Label {
        text: qsTr("Color the Markdown source")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Switch {
        objectName: "coloringSwitch"
        checked: section.configuration.coloring
        onToggled: section.configuration.coloring = checked
    }

    // EDIT-15
    Label {
        text: qsTr("Typed triggers open their pickers")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Switch {
        objectName: "triggersSwitch"
        checked: section.configuration.triggers
        onToggled: section.configuration.triggers = checked
    }

    // LINK-12
    Label {
        text: qsTr("Note links")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    ComboBox {
        textRole: "text"
        valueRole: "value"
        currentIndex: count > 0 ? indexOfValue(section.configuration.linkStyle) : -1
        model: [
            {
                value: AppConfiguration.LinkStyle.WikiName,
                text: "[[filename]]"
            },
            {
                value: AppConfiguration.LinkStyle.WikiNameAndTitle,
                text: "[[filename|title]]"
            },
            {
                value: AppConfiguration.LinkStyle.Markdown,
                text: "[title](filename.md)"
            }
        ]
        Layout.fillWidth: true
        onActivated: section.configuration.linkStyle = currentValue
    }

    // LINK-13
    Label {
        text: qsTr("Links start at the root of the repository")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Switch {
        objectName: "linksFromRootSwitch"
        checked: section.configuration.linksFromRoot
        onToggled: section.configuration.linksFromRoot = checked
    }

    Label {
        text: qsTr("Text snippets")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Button {
        objectName: "snippetsButton"
        text: qsTr("Edit")
        onClicked: section.pageRequested(Qt.resolvedUrl("SnippetsPage.qml"))
    }

    component SectionTitle: Label {
        variant: Label.Heading5
        Layout.columnSpan: section.columns
        Layout.topMargin: section.maps.spacing.margin.marginSM
    }
}
