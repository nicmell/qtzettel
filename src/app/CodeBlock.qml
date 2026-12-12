pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib
import QtUiLib.Theme

// A code block or a math block (D6) of the viewer: its source in the code
// font, in a box. A long line scrolls inside the box.
Item {
    id: block

    required property int index
    required property string text
    required property int listDepth
    required property int quoteDepth
    required property real columnX
    required property real columnWidth
    required property real zoom
    required property string codeFamily
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property real indent: (block.listDepth + block.quoteDepth) * Math.round(block.maps.size.scale.sizeLG * block.zoom)
    readonly property real padding: block.maps.spacing.padding.paddingSM

    signal tapped

    implicitHeight: frame.height + block.maps.spacing.margin.marginSM * block.zoom

    Rectangle {
        id: frame

        x: block.columnX + block.indent
        width: block.columnWidth - block.indent
        height: source.height + 2 * block.padding
        radius: block.maps.radius.borderRadiusLG
        color: block.maps.colors.border.colorFillTertiary

        Flickable {
            id: source

            objectName: "codeFlickable"
            x: block.padding
            y: block.padding
            width: parent.width - 2 * block.padding
            height: label.implicitHeight
            contentWidth: label.implicitWidth
            contentHeight: label.implicitHeight
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            Label {
                id: label

                topPadding: 0
                bottomPadding: 0
                font.family: block.codeFamily
                font.pixelSize: Math.round(block.maps.typography.text.fontSize * block.zoom)
                textFormat: Text.RichText
                text: block.text
            }

            ScrollBar.horizontal: ScrollBar {}
        }

        TapHandler {
            onTapped: block.tapped()
        }
    }
}
