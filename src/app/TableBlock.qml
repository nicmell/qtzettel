pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// A table of the viewer: a grid of rich text cells with borders, which scrolls
// sideways when it is wider than the column.
Item {
    id: block

    required property list<string> cells
    required property int columns
    required property list<int> alignments
    required property int listDepth
    required property int quoteDepth
    required property real columnX
    required property real columnWidth
    required property real zoom
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property real indent: (block.listDepth + block.quoteDepth) * Math.round(block.maps.size.scale.sizeLG * block.zoom)

    signal linkActivated(link: string)
    signal linkHeld(link: string)

    implicitHeight: grid.implicitHeight + block.maps.spacing.margin.marginSM * block.zoom

    Flickable {
        objectName: "tableFlickable"
        x: block.columnX + block.indent
        width: block.columnWidth - block.indent
        height: grid.implicitHeight
        contentWidth: grid.implicitWidth
        contentHeight: grid.implicitHeight
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        // The spacing of the grid shows this color as the borders.
        Rectangle {
            width: grid.implicitWidth
            height: grid.implicitHeight
            color: block.maps.colors.border.colorBorderSecondary

            GridLayout {
                id: grid

                columns: Math.max(1, block.columns)
                columnSpacing: block.maps.metrics.borderWidth
                rowSpacing: block.maps.metrics.borderWidth

                Repeater {
                    model: block.cells

                    Rectangle {
                        id: cell

                        required property int index
                        required property string modelData
                        readonly property bool header: cell.index < block.columns

                        color: cell.header ? block.maps.colors.background.colorBgAlter : block.maps.colors.background.colorBgContainer
                        implicitWidth: Math.min(cellText.implicitWidth, 320 * block.zoom) + 2 * block.maps.spacing.padding.paddingSM
                        implicitHeight: cellText.implicitHeight + 2 * block.maps.spacing.padding.paddingXS
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        Label {
                            id: cellText

                            // True after a long-press, so that its release does
                            // not follow the link.
                            property bool held

                            function holdAt(position: point) {
                                const link = cellText.linkAt(position.x, position.y);
                                if (link !== "")
                                    block.linkHeld(link);
                            }

                            x: block.maps.spacing.padding.paddingSM
                            y: block.maps.spacing.padding.paddingXS
                            width: cell.width - 2 * block.maps.spacing.padding.paddingSM
                            variant: Label.BodyLarge
                            font.pixelSize: Math.round(block.maps.typography.text.fontSizeLG * block.zoom)
                            font.weight: cell.header ? block.maps.typography.fontWeightStrong : Font.Normal
                            horizontalAlignment: block.alignments[cell.index % Math.max(1, block.columns)] ?? Text.AlignLeft
                            textFormat: Text.RichText
                            wrapMode: Text.Wrap
                            text: cell.modelData
                            onLinkActivated: link => {
                                if (!cellText.held)
                                    block.linkActivated(link);
                            }

                            HoverHandler {
                                cursorShape: cellText.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor
                            }

                            TapHandler {
                                acceptedButtons: Qt.RightButton
                                // Touch taps reach a handler of any button.
                                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                                onTapped: eventPoint => cellText.holdAt(eventPoint.position)
                            }

                            TapHandler {
                                id: press

                                onPressedChanged: {
                                    if (press.pressed)
                                        cellText.held = false;
                                }
                                onLongPressed: {
                                    cellText.held = true;
                                    cellText.holdAt(press.point.position);
                                }
                            }
                        }
                    }
                }
            }
        }

        ScrollBar.horizontal: ScrollBar {}
    }
}
