pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib

// LINK-14 and NAV-30: the other documents with a link to the open document.
DocumentPanel {
    id: panel

    PanelList {
        id: list

        objectName: "backlinksList"
        anchors.fill: parent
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
            horizontalPadding: list.maps.spacing.padding.paddingBase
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
}
