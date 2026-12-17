pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// A note that a search found: its title, the text around the match, and its
// date.
ItemDelegate {
    id: row

    required property string title
    // Rich text that SearchResultModel escaped.
    required property string snippet
    required property string date
    readonly property MapTokens maps: Theme.maps as MapTokens

    objectName: "searchResultRow"
    text: row.title

    contentItem: ColumnLayout {
        spacing: 0

        RowLayout {
            spacing: row.spacing
            Layout.fillWidth: true

            Label {
                text: row.title
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.weight: row.maps.typography.fontWeightStrong
                Layout.fillWidth: true
            }

            Label {
                variant: Label.BodySmall
                text: row.date
                textFormat: Text.PlainText
                color: row.maps.colors.text.colorTextSecondary
            }
        }

        Label {
            objectName: "resultSnippet"
            visible: row.snippet !== ""
            text: row.snippet
            textFormat: Text.StyledText
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            color: row.maps.colors.text.colorTextSecondary
            Layout.fillWidth: true
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: row.maps.metrics.borderWidth
        color: row.maps.colors.border.colorBorderSecondary
    }
}
