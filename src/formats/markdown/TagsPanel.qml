pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib
import QtZettel.Base

// Q-16 and TAG-09: the tags of the open note. A tap searches for the tag.
DocumentPanel {
    id: panel

    readonly property NoteView noteView: panel.view ? panel.view as NoteView : null

    OpenNote {
        id: openNote

        session: panel.noteView?.session ?? null
    }

    PanelList {
        id: list

        objectName: "tagsList"
        anchors.fill: parent
        emptyText: qsTr("No tags")
        model: openNote.tags

        delegate: ItemDelegate {
            id: tagRow

            required property string modelData

            width: ListView.view.width
            horizontalPadding: list.maps.spacing.padding.paddingBase
            text: tagRow.modelData
            onClicked: openNote.searchTag(tagRow.modelData)

            contentItem: Label {
                text: "#" + tagRow.modelData
                textFormat: Text.PlainText
                elide: Text.ElideRight
            }
        }
    }
}
