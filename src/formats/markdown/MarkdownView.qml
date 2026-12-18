pragma ComponentBehavior: Bound

import QtQuick
import QtQml.Models
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// D3: the open note in view mode, with a delegate for each type of row. The
// text stands in a centered column.
ListView {
    id: view

    required property NoteSession session
    required property AppConfiguration configuration
    // VIEW-08: the factor of the size of the text, from 0.5 to 3.
    property real zoom: 1
    // VIEW-07
    property alias findText: document.findText
    readonly property alias matchCount: document.matchCount
    readonly property alias currentMatch: document.currentMatch
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property real margin: view.width >= 600 ? view.maps.spacing.padding.paddingLG : view.maps.spacing.padding.paddingBase
    readonly property real widestColumn: 720
    readonly property real columnWidth: Math.min(view.widestColumn, view.width - 2 * view.margin)
    readonly property real columnX: Math.round((view.width - view.columnWidth) / 2)
    // The source line at the top of the view before a reset of the rows, and
    // how far the view is scrolled into the row of that line.
    property int keptLine: -1
    property real keptOffset: 0

    // NOTE-03
    signal editRequested
    // LINK-05
    signal folderShown
    signal failed(message: string)
    signal notified(message: string)

    // Puts `row` at the top of the view.
    function showRow(row: int) {
        if (row < 0)
            return;
        // The first call makes the rows near `row` at estimated positions.
        // The second one takes the real position of `row`.
        view.positionViewAtIndex(row, ListView.Beginning);
        view.positionViewAtIndex(row, ListView.Beginning);
    }

    // NAV-27: the heading of the outline at `line`.
    function showLine(line: int) {
        view.showRow(document.rowForLine(line));
    }

    function topRow(): int {
        return view.indexAt(1, view.contentY + view.topMargin + 1);
    }

    // Keeps the source line at the top in keptLine, and how far the view is
    // scrolled into the row of that line in keptOffset.
    function keepPlace() {
        const row = view.topRow();
        const item = view.itemAtIndex(row);
        view.keptLine = document.lineAt(row);
        view.keptOffset = item ? view.contentY - item.y : 0;
    }

    // Shows the kept line at the top, at the kept offset in its row.
    function showKeptPlace() {
        const row = document.rowForLine(view.keptLine);
        view.showRow(row);
        const item = view.itemAtIndex(row);
        if (item && document.lineAt(row) === view.keptLine)
            view.contentY = item.y + view.keptOffset;
    }

    function zoomBy(factor: real) {
        view.zoom = Math.min(3, Math.max(0.5, view.zoom * factor));
    }

    function findNext() {
        document.findNext();
    }

    function findPrevious() {
        document.findPrevious();
    }

    // VIEW-05: a long-press or a right-click on a link. A spoiler copies its
    // text.
    function holdLink(link: string) {
        const spoiler = router.spoilerOf(link);
        if (spoiler >= 0) {
            document.copySpoiler(spoiler);
            view.notified(qsTr("Copied the hidden text"));
            return;
        }
        const target = router.targetOf(link);
        if (target === "")
            return;
        linkMenu.link = link;
        linkMenu.target = target;
        linkMenu.popup();
    }

    objectName: "markdownView"
    clip: true
    topMargin: view.margin
    bottomMargin: view.margin
    boundsBehavior: Flickable.StopAtBounds
    model: NoteDocumentModel {
        id: document

        session: view.session
        configuration: view.configuration
        shown: view.visible
        linkColor: view.maps.colors.colorLink
        invalidLinkColor: view.maps.colors.status.colorErrorText
        markColor: view.maps.colors.status.colorWarningBg
        codeColor: view.maps.colors.border.colorFillTertiary
        spoilerColor: view.maps.colors.text.colorTextTertiary
        matchColor: view.maps.colors.highlight.bg
        currentMatchColor: view.maps.colors.highlight.activeBg
        onModelAboutToBeReset: view.keepPlace()
        onRowsRebuilt: sameNote => {
            if (sameNote)
                view.showKeptPlace();
            else
                view.positionViewAtBeginning();
        }
        onFindChanged: {
            if (document.currentMatchRow >= 0)
                view.positionViewAtIndex(document.currentMatchRow, ListView.Contain);
        }
    }

    delegate: DelegateChooser {
        role: "kind"

        DelegateChoice {
            roleValue: NoteDocumentModel.Kind.Code

            CodeBlock {
                id: codeRow

                objectName: "markdownRow"
                width: view.width
                columnX: view.columnX
                columnWidth: view.columnWidth
                zoom: view.zoom
                codeFamily: document.codeFont.family
                // VIEW-03
                onTapped: {
                    document.copyCode(codeRow.index);
                    view.notified(qsTr("Copied the code"));
                }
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
                onLinkActivated: link => router.activate(link)
                onLinkHeld: link => view.holdLink(link)
            }
        }

        DelegateChoice {
            roleValue: NoteDocumentModel.Kind.Image

            ImageBlock {
                objectName: "markdownRow"
                width: view.width
                columnX: view.columnX
                columnWidth: view.columnWidth
                widestColumn: view.widestColumn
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
                id: textRow

                objectName: "markdownRow"
                width: view.width
                columnX: view.columnX
                columnWidth: view.columnWidth
                zoom: view.zoom
                onLinkActivated: link => router.activate(link)
                onLinkHeld: link => view.holdLink(link)
                onTaskToggled: document.toggleTask(textRow.index)
            }
        }
    }

    LinkRouter {
        id: router

        session: view.session
        onLineRequested: line => view.showLine(line)
        onHeadingRequested: heading => view.showRow(document.rowForHeading(heading))
        onFootnoteRequested: number => view.showRow(document.rowForFootnote(number))
        onSpoilerRequested: spoiler => document.showSpoiler(spoiler)
        onNoteOffered: title => {
            createDialog.noteTitle = title;
            createDialog.open();
        }
        onFolderShown: view.folderShown()
        onFailed: message => view.failed(message)
    }

    TapHandler {
        onDoubleTapped: view.editRequested()
    }

    PinchHandler {
        id: pinch

        property real startZoom: 1

        target: null
        onActiveChanged: {
            if (pinch.active)
                pinch.startZoom = view.zoom;
        }
        onActiveScaleChanged: view.zoom = Math.min(3, Math.max(0.5, pinch.startZoom * pinch.activeScale))
    }

    WheelHandler {
        target: null
        acceptedModifiers: Qt.ControlModifier
        onWheel: event => view.zoomBy(event.angleDelta.y > 0 ? 1.1 : 1 / 1.1)
    }

    Shortcut {
        // The key of "+" without Shift on a US keyboard.
        sequences: [StandardKey.ZoomIn, "Ctrl+="]
        enabled: view.visible
        onActivated: view.zoomBy(1.1)
    }

    Shortcut {
        sequences: [StandardKey.ZoomOut]
        enabled: view.visible
        onActivated: view.zoomBy(1 / 1.1)
    }

    Menu {
        id: linkMenu

        property string link
        property string target

        objectName: "linkMenu"

        MenuItem {
            enabled: false
            text: linkMenu.target
        }

        MenuSeparator {}

        MenuItem {
            text: qsTr("Open")
            onTriggered: router.activate(linkMenu.link)
        }

        MenuItem {
            text: qsTr("Copy link")
            onTriggered: {
                router.copyTarget(linkMenu.link);
                view.notified(qsTr("Copied the link"));
            }
        }
    }

    // Q-06
    ConfirmDialog {
        id: createDialog

        property string noteTitle

        objectName: "createNoteDialog"
        title: qsTr("New note")
        text: qsTr("No note has the name %1. Create it in the folder of this note?").arg(createDialog.noteTitle)
        acceptText: qsTr("Create")
        acceptRole: Button.Accent
        onAccepted: router.createNote(createDialog.noteTitle)
    }

    ScrollBar.vertical: ScrollBar {}
}
