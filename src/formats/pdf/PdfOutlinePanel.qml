pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib
import QtZettel.Base

// PDF-08: the outline of the open PDF file.
DocumentPanel {
    id: panel

    // A cast runs only on an item: see PdfPages.pageAt().
    readonly property PdfView pdf: panel.view ? panel.view as PdfView : null

    PanelList {
        id: list

        objectName: "pdfOutlineList"
        anchors.fill: parent
        emptyText: qsTr("No outline")
        model: panel.pdf ? panel.pdf.pdfFile.outline : null

        delegate: ItemDelegate {
            id: entry

            required property string title
            required property int level
            required property int page
            required property real placeTop

            width: ListView.view.width
            leftPadding: list.maps.spacing.padding.paddingBase * (1 + entry.level)
            rightPadding: list.maps.spacing.padding.paddingBase
            enabled: entry.page >= 0
            text: entry.title
            onClicked: {
                if (!panel.pdf)
                    return;
                panel.pdf.placeTop = entry.placeTop;
                panel.placeRequested(entry.page);
            }

            contentItem: Label {
                text: entry.title
                textFormat: Text.PlainText
                elide: Text.ElideRight
            }
        }
    }
}
