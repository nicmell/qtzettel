pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// PDF-08: a small image of each page of the open PDF file.
DocumentPanel {
    id: panel

    // A cast runs only on an item: see PdfPages.pageAt().
    readonly property PdfView pdf: panel.view ? panel.view as PdfView : null
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property real thumbnailWidth: 120

    GridView {
        id: grid

        objectName: "pdfPagesList"
        anchors.fill: parent
        anchors.margins: panel.maps.spacing.margin.marginXS
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        cellWidth: Math.max(panel.thumbnailWidth, grid.width / Math.max(1, Math.floor(grid.width / (panel.thumbnailWidth + panel.maps.spacing.margin.marginSM))))
        cellHeight: panel.thumbnailWidth * 1.5
        model: panel.pdf ? panel.pdf.pdfFile.pages : null

        delegate: ItemDelegate {
            id: cell

            required property int index
            required property size pointSize
            required property url thumbnail
            readonly property real aspect: cell.pointSize.width > 0 ? cell.pointSize.height / cell.pointSize.width : 1.3

            width: grid.cellWidth
            height: grid.cellHeight
            padding: panel.maps.spacing.padding.paddingXS
            highlighted: panel.pdf !== null && panel.pdf.currentPage === cell.index
            text: qsTr("Page %1").arg(cell.index + 1)
            onClicked: panel.placeRequested(cell.index)

            contentItem: Item {
                Rectangle {
                    readonly property real fit: Math.min(1, (cell.availableHeight - number.implicitHeight - panel.maps.spacing.margin.marginXXS) / (panel.thumbnailWidth * cell.aspect))

                    anchors.horizontalCenter: parent.horizontalCenter
                    width: panel.thumbnailWidth * fit
                    height: panel.thumbnailWidth * cell.aspect * fit
                    color: panel.pdf !== null && panel.pdf.darkPages ? "black" : "white"
                    border.color: panel.maps.colors.border.colorBorderSecondary

                    Image {
                        anchors.fill: parent
                        source: cell.thumbnail
                        sourceSize: Qt.size(parent.width * Screen.devicePixelRatio, parent.height * Screen.devicePixelRatio)
                        asynchronous: true
                        cache: false
                        fillMode: Image.PreserveAspectFit
                    }
                }
            }

            Label {
                id: number

                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: cell.bottomPadding
                variant: Label.BodySmall
                text: cell.index + 1
            }
        }

        ScrollBar.vertical: ScrollBar {}
    }
}
