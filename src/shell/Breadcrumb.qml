pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib
import QtZettel.Base

// NAV-02: one button for each part of the path of the current folder, from
// the root of the repository. The last parts stay in view, and the rest
// scrolls sideways.
Flickable {
    id: breadcrumb

    required property Workspace workspace
    readonly property list<string> parts: breadcrumb.workspace.folder === "" ? [] : breadcrumb.workspace.folder.split("/")

    function showEnd() {
        breadcrumb.contentX = Math.max(0, breadcrumb.contentWidth - breadcrumb.width);
    }

    objectName: "breadcrumb"
    implicitHeight: buttons.implicitHeight
    contentWidth: buttons.implicitWidth
    contentHeight: breadcrumb.height
    clip: true
    flickableDirection: Flickable.HorizontalFlick
    boundsBehavior: Flickable.StopAtBounds
    onContentWidthChanged: breadcrumb.showEnd()
    onWidthChanged: breadcrumb.showEnd()

    Row {
        id: buttons

        PathButton {
            text: breadcrumb.workspace.repositoryTitle
            onClicked: breadcrumb.workspace.folder = ""
        }

        Repeater {
            model: breadcrumb.parts

            Row {
                id: part

                required property int index
                required property string modelData

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    source: "icons/caret-right.svg"
                }

                PathButton {
                    text: part.modelData
                    onClicked: breadcrumb.workspace.folder = breadcrumb.parts.slice(0, part.index + 1).join("/")
                }
            }
        }
    }

    component PathButton: ToolButton {
        id: button

        objectName: "breadcrumbPart"
        contentItem: Label {
            text: button.text
            textFormat: Text.PlainText
        }
    }
}
