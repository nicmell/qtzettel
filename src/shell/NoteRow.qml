pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// A note, or a file that is not a note, in the notes list. The compact layout
// leaves out the preview.
ItemDelegate {
    id: row

    required property int kind
    required property string name
    required property string title
    required property string preview
    required property string date
    required property bool pinned
    property int rowText: AppConfiguration.RowText.Title
    property bool compact
    property bool previewShown: true
    property int previewLines: 1
    readonly property MapTokens maps: Theme.maps as MapTokens

    objectName: "noteRow"
    text: row.rowText === AppConfiguration.RowText.FileName ? row.name : row.title

    contentItem: ColumnLayout {
        spacing: 0

        RowLayout {
            spacing: row.spacing
            Layout.fillWidth: true

            Icon {
                source: row.kind === NoteListModel.Kind.File ? "icons/file.svg" : "icons/file-text.svg"
            }

            Rectangle {
                objectName: "pinMark"
                visible: row.pinned
                implicitWidth: row.maps.size.scale.sizeXS
                implicitHeight: row.maps.size.scale.sizeXS
                radius: row.maps.radius.roundRadius
                color: row.maps.colors.primary.colorPrimary
            }

            Label {
                objectName: "rowTitle"
                text: row.text
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.weight: row.maps.typography.fontWeightStrong
                Layout.fillWidth: true
            }

            Label {
                objectName: "rowDate"
                variant: Label.BodySmall
                text: row.date
                textFormat: Text.PlainText
                color: row.maps.colors.text.colorTextSecondary
            }
        }

        Label {
            visible: row.rowText === AppConfiguration.RowText.TitleAndFileName
            variant: Label.BodySmall
            text: row.name
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            color: row.maps.colors.text.colorTextSecondary
            Layout.fillWidth: true
        }

        Label {
            objectName: "rowPreview"
            visible: !row.compact && row.previewShown && row.preview !== ""
            text: row.preview
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            maximumLineCount: row.previewLines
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
