pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// SYNC-10: the lines of the sync log, newest first.
Page {
    id: page

    required property SyncController sync
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal closeRequested

    objectName: "syncLogPage"

    header: ToolBar {
        RowLayout {
            anchors.fill: parent

            ToolButton {
                display: AbstractButton.IconOnly
                text: qsTr("Back")
                icon.source: "icons/arrow-left.svg"
                onClicked: page.closeRequested()
            }

            Label {
                variant: Label.Heading5
                elide: Label.ElideRight
                text: qsTr("Sync log")
                Layout.fillWidth: true
            }
        }
    }

    ListView {
        id: log

        objectName: "syncLog"
        anchors.fill: parent
        clip: true
        model: page.sync.logLines

        Label {
            objectName: "syncLogEmpty"
            anchors.centerIn: parent
            visible: log.count === 0
            text: qsTr("No sync yet")
            textFormat: Text.PlainText
            color: page.maps.colors.text.colorTextSecondary
        }

        delegate: Label {
            required property string modelData

            width: ListView.view.width
            padding: 4
            text: modelData
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }

        ScrollBar.vertical: ScrollBar {}
    }
}
