import QtQuick
import QtUiLib
import QtUiLib.Theme

// The list of a tab of the right panel, with a text when it is empty.
ListView {
    id: list

    property string emptyText
    readonly property MapTokens maps: Theme.maps as MapTokens

    clip: true
    boundsBehavior: Flickable.StopAtBounds

    Label {
        objectName: list.objectName + "Empty"
        anchors.centerIn: parent
        visible: list.count === 0
        text: list.emptyText
        color: list.maps.colors.text.colorTextSecondary
    }

    ScrollBar.vertical: ScrollBar {}
}
