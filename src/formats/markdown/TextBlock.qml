pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib
import QtUiLib.Theme

// A row of the viewer with rich text: a heading, a paragraph, a footnote or the
// contents. The first row of a list item shows its marker or its checkbox
// before the text.
Item {
    id: block

    required property int index
    required property int kind
    required property string text
    required property int level
    required property int listDepth
    required property int quoteDepth
    required property string marker
    required property int task
    required property real columnX
    required property real columnWidth
    required property real zoom
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property bool heading: block.kind === NoteDocumentModel.Kind.Heading
    readonly property bool contents: block.kind === NoteDocumentModel.Kind.Contents
    readonly property bool footnote: block.kind === NoteDocumentModel.Kind.Footnote
    readonly property real step: Math.round(block.maps.size.scale.sizeLG * block.zoom)
    readonly property real indent: (block.listDepth + block.quoteDepth + (block.footnote ? 1 : 0)) * block.step
    readonly property real boxGap: block.maps.spacing.margin.marginXXS * block.zoom
    // The box of a task at the first level is wider than the indent.
    readonly property real textIndent: block.task === NoteDocumentModel.Task.None ? block.indent : Math.max(block.indent, taskBox.width + block.boxGap)
    readonly property list<real> headingSizes: [block.maps.typography.heading.fontSizeHeading1, block.maps.typography.heading.fontSizeHeading2, block.maps.typography.heading.fontSizeHeading3, block.maps.typography.heading.fontSizeHeading4, block.maps.typography.heading.fontSizeHeading5, block.maps.typography.text.fontSizeLG]
    readonly property real fontSize: block.heading ? block.headingSizes[block.level - 1] : block.footnote ? block.maps.typography.text.fontSize : block.maps.typography.text.fontSizeLG
    readonly property real topGap: block.heading ? block.maps.spacing.margin.marginSM * block.zoom : 0
    readonly property real bottomGap: (block.listDepth > 0 && !block.heading ? block.maps.spacing.margin.marginXXS : block.maps.spacing.margin.marginSM) * block.zoom
    readonly property real padding: block.contents ? block.maps.spacing.padding.paddingSM : 0

    // True after a long-press, so that its release does not follow the link.
    property bool held

    signal linkActivated(link: string)
    signal linkHeld(link: string)
    signal taskToggled

    // A long-press or a right-click on a link.
    function holdAt(position: point) {
        const link = content.linkAt(position.x, position.y);
        if (link !== "")
            block.linkHeld(link);
    }

    implicitHeight: block.topGap + content.implicitHeight + 2 * block.padding + block.bottomGap

    Repeater {
        model: block.quoteDepth

        Rectangle {
            id: bar

            required property int index

            x: block.columnX + bar.index * block.step + Math.round(block.step / 4)
            y: block.topGap
            width: Math.max(2, Math.round(3 * block.zoom))
            height: content.implicitHeight
            color: block.maps.colors.border.colorBorder
        }
    }

    Rectangle {
        visible: block.contents
        x: block.columnX + block.indent
        y: block.topGap
        width: block.columnWidth - block.indent
        height: content.implicitHeight + 2 * block.padding
        radius: block.maps.radius.borderRadiusLG
        color: "transparent"
        border.color: block.maps.colors.border.colorBorderSecondary
        border.width: block.maps.metrics.borderWidth
    }

    Label {
        objectName: "rowMarker"
        visible: block.marker !== "" && block.task === NoteDocumentModel.Task.None
        x: block.columnX + block.indent - width - block.maps.spacing.margin.marginXS * block.zoom
        y: block.topGap
        font.pixelSize: Math.round(block.fontSize * block.zoom)
        text: block.marker
        textFormat: Text.PlainText
        color: block.maps.colors.text.colorTextSecondary
    }

    CheckBox {
        id: taskBox

        objectName: "taskBox"
        visible: block.task !== NoteDocumentModel.Task.None
        x: block.columnX + block.textIndent - width - block.boxGap
        y: block.topGap + Math.max(0, (content.lineHeight - height) / 2)
        padding: 0
        checkable: false
        checked: block.task === NoteDocumentModel.Task.Done
        onClicked: block.taskToggled()
    }

    Label {
        id: content

        objectName: "rowText"
        x: block.columnX + block.textIndent + block.padding
        y: block.topGap + block.padding
        width: block.columnWidth - block.textIndent - 2 * block.padding
        variant: block.heading ? Math.min(block.level - 1, Label.BodyLarge) : block.footnote ? Label.Body : Label.BodyLarge
        font.pixelSize: Math.round(block.fontSize * block.zoom)
        font.weight: block.heading ? block.maps.typography.fontWeightStrong : Font.Normal
        color: block.quoteDepth > 0 ? block.maps.colors.text.colorTextSecondary : block.maps.colors.text.colorText
        textFormat: Text.RichText
        wrapMode: Text.Wrap
        text: block.text
        onLinkActivated: link => {
            if (!block.held)
                block.linkActivated(link);
        }

        HoverHandler {
            cursorShape: content.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor
        }

        TapHandler {
            acceptedButtons: Qt.RightButton
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onTapped: eventPoint => block.holdAt(eventPoint.position)
        }

        TapHandler {
            id: press

            onPressedChanged: {
                if (press.pressed)
                    block.held = false;
            }
            onLongPressed: {
                block.held = true;
                block.holdAt(press.point.position);
            }
        }
    }
}
