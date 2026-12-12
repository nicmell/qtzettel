pragma ComponentBehavior: Bound

import QtQuick
import QtQml.Models
import QtUiLib
import QtUiLib.Theme

// D3: the open note in view mode, with a delegate for each type of row. The
// text stands in a centered column.
ListView {
    id: view

    required property Workspace workspace
    required property AppConfiguration configuration
    property real zoom: 1
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property real margin: view.width >= 600 ? view.maps.spacing.padding.paddingLG : view.maps.spacing.padding.paddingBase
    readonly property real columnWidth: Math.min(720, view.width - 2 * view.margin)
    readonly property real columnX: Math.round((view.width - view.columnWidth) / 2)
    // The source line at the top of the view before a reset of the rows.
    property int keptLine: -1

    // Puts `row` at the top of the view.
    function showRow(row: int) {
        if (row < 0)
            return;
        // The first call makes the rows near `row` at estimated positions.
        // The second one takes the real position of `row`.
        view.positionViewAtIndex(row, ListView.Beginning);
        view.positionViewAtIndex(row, ListView.Beginning);
    }

    function topRow(): int {
        return view.indexAt(1, view.contentY + view.topMargin + 1);
    }

    objectName: "markdownView"
    clip: true
    topMargin: view.margin
    bottomMargin: view.margin
    boundsBehavior: Flickable.StopAtBounds
    model: NoteDocumentModel {
        id: document

        workspace: view.workspace
        configuration: view.configuration
        linkColor: view.maps.colors.colorLink
        invalidLinkColor: view.maps.colors.status.colorErrorText
        markColor: view.maps.colors.status.colorWarningBg
        codeColor: view.maps.colors.border.colorFillTertiary
        spoilerColor: view.maps.colors.text.colorTextTertiary
        onModelAboutToBeReset: view.keptLine = document.lineAt(view.topRow())
        onRowsRebuilt: sameNote => {
            if (sameNote)
                view.showRow(document.rowForLine(view.keptLine));
            else
                view.positionViewAtBeginning();
        }
    }

    delegate: DelegateChooser {
        role: "kind"

        DelegateChoice {
            roleValue: NoteDocumentModel.Kind.Code

            CodeBlock {
                objectName: "markdownRow"
                width: view.width
                columnX: view.columnX
                columnWidth: view.columnWidth
                zoom: view.zoom
                codeFamily: document.codeFont.family
            }
        }

        DelegateChoice {
            roleValue: NoteDocumentModel.Kind.Math

            CodeBlock {
                objectName: "markdownRow"
                width: view.width
                columnX: view.columnX
                columnWidth: view.columnWidth
                zoom: view.zoom
                codeFamily: document.codeFont.family
            }
        }

        DelegateChoice {
            roleValue: NoteDocumentModel.Kind.Table

            TableBlock {
                objectName: "markdownRow"
                width: view.width
                columnX: view.columnX
                columnWidth: view.columnWidth
                zoom: view.zoom
            }
        }

        DelegateChoice {
            roleValue: NoteDocumentModel.Kind.Image

            ImageBlock {
                objectName: "markdownRow"
                width: view.width
                columnX: view.columnX
                columnWidth: view.columnWidth
                zoom: view.zoom
            }
        }

        DelegateChoice {
            roleValue: NoteDocumentModel.Kind.Rule

            Item {
                id: rule

                required property int listDepth
                required property int quoteDepth
                readonly property real indent: (rule.listDepth + rule.quoteDepth) * view.maps.size.scale.sizeLG * view.zoom

                objectName: "markdownRow"
                width: view.width
                implicitHeight: 2 * view.maps.spacing.margin.marginBase

                Rectangle {
                    x: view.columnX + rule.indent
                    y: view.maps.spacing.margin.marginBase
                    width: view.columnWidth - rule.indent
                    height: view.maps.metrics.borderWidth
                    color: view.maps.colors.border.colorBorder
                }
            }
        }

        DelegateChoice {
            TextBlock {
                objectName: "markdownRow"
                width: view.width
                columnX: view.columnX
                columnWidth: view.columnWidth
                zoom: view.zoom
            }
        }
    }

    ScrollBar.vertical: ScrollBar {}
}
