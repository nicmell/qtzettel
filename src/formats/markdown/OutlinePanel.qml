pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib
import QtZettel.Base

// NAV-26 and NAV-27: the headings of the open note. A tap shows the heading.
DocumentPanel {
    id: panel

    readonly property NoteView noteView: panel.view ? panel.view as NoteView : null

    PanelList {
        id: list

        objectName: "outlineList"
        anchors.fill: parent
        emptyText: qsTr("No headings")
        model: OutlineModel {
            session: panel.noteView?.session ?? null
        }

        delegate: ItemDelegate {
            id: headingRow

            required property string title
            required property int level
            required property int line

            width: ListView.view.width
            leftPadding: list.maps.spacing.padding.paddingBase + (headingRow.level - 1) * list.maps.spacing.padding.paddingBase
            text: headingRow.title
            onClicked: panel.placeRequested(headingRow.line)

            contentItem: Label {
                text: headingRow.title
                textFormat: Text.PlainText
                elide: Text.ElideRight
            }
        }
    }
}
