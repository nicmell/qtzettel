pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib
import QtUiLib.Theme

// An image of the viewer, never wider than the column. Until it loads, or when
// it cannot load, its alt text shows.
Item {
    id: block

    required property url source
    required property string alt
    required property int imageWidth
    required property int listDepth
    required property int quoteDepth
    required property real columnX
    required property real columnWidth
    // The width of the column in the widest window. The size of the image
    // that loads follows it and not the window, so that a resize loads
    // nothing again.
    required property real widestColumn
    required property real zoom
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property real indent: (block.listDepth + block.quoteDepth) * Math.round(block.maps.size.scale.sizeLG * block.zoom)
    readonly property real maximumWidth: block.columnWidth - block.indent
    readonly property bool loaded: image.status === Image.Ready && image.implicitWidth > 0

    implicitHeight: (block.loaded ? image.height : altText.implicitHeight) + block.maps.spacing.margin.marginSM * block.zoom

    Image {
        id: image

        objectName: "noteImage"
        visible: block.loaded
        x: block.columnX + block.indent
        width: Math.min(block.imageWidth > 0 ? block.imageWidth : image.implicitWidth, block.maximumWidth)
        height: image.implicitWidth > 0 ? Math.round(image.width * image.implicitHeight / image.implicitWidth) : 0
        source: block.source
        sourceSize.width: Math.round(block.widestColumn * Screen.devicePixelRatio)
        asynchronous: true

        // VIEW-12 and VIEW-13
        TapHandler {
            onTapped: Qt.openUrlExternally(block.source)
        }
    }

    Label {
        id: altText

        visible: !block.loaded
        x: block.columnX + block.indent
        width: block.maximumWidth
        variant: Label.BodyLarge
        font.pixelSize: Math.round(block.maps.typography.text.fontSizeLG * block.zoom)
        font.italic: true
        color: block.maps.colors.text.colorTextSecondary
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        text: block.alt
    }
}
