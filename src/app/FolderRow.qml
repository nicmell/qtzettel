pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// A folder in the notes list, in both layouts.
ItemDelegate {
    id: row

    required property string name
    readonly property MapTokens maps: Theme.maps as MapTokens

    objectName: "folderRow"
    text: row.name

    contentItem: RowLayout {
        spacing: row.spacing

        Icon {
            source: "icons/folder.svg"
        }

        Label {
            text: row.name
            textFormat: Text.PlainText
            elide: Text.ElideRight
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
