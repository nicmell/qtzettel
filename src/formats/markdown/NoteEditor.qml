pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// NOTE-02: the open note in edit mode, as its Markdown source.
Item {
    id: noteEditor

    required property Workspace workspace
    required property NoteSession session
    required property AppConfiguration configuration
    // True in edit mode.
    property alias active: controller.active
    // EDIT-14 and Q-09: the window shows the text alone, in a centered column.
    property bool focusMode: false
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property real margin: noteEditor.width >= 600 ? noteEditor.maps.spacing.padding.paddingLG : noteEditor.maps.spacing.padding.paddingBase
    readonly property real sideMargin: noteEditor.focusMode ? Math.max(noteEditor.margin, (noteEditor.width - 720) / 2) : noteEditor.margin
    // The state of the last save, as the header shows it.
    readonly property string saveState: {
        switch (controller.state) {
        case DocumentSaver.State.Changed:
            return qsTr("Edited");
        case DocumentSaver.State.Saving:
            return qsTr("Saving");
        case DocumentSaver.State.Conflict:
            return qsTr("Conflict");
        case DocumentSaver.State.Error:
            return qsTr("Not saved");
        default:
            return qsTr("Saved");
        }
    }

    signal failed(message: string)
    signal notified(message: string)
    // The user asked for the find bar.
    signal findRequested

    // EDIT-04
    function leave() {
        controller.leave();
    }

    function run(action: int) {
        const cursor = sourceText.cursorPosition;
        switch (action) {
        case EditorActions.Action.FocusMode:
            noteEditor.focusMode = !noteEditor.focusMode;
            break;
        case EditorActions.Action.FindReplace:
            noteEditor.findRequested();
            break;
        case EditorActions.Action.NoteLink:
            noteEditor.openPicker(PickerModel.Kind.Notes, cursor, cursor);
            break;
        case EditorActions.Action.Tag:
            noteEditor.openPicker(PickerModel.Kind.Tags, cursor, cursor);
            break;
        case EditorActions.Action.Author:
            noteEditor.openPicker(PickerModel.Kind.Authors, cursor, cursor);
            break;
        case EditorActions.Action.Snippets:
            noteEditor.openPicker(PickerModel.Kind.Snippets, cursor, cursor);
            break;
        case EditorActions.Action.Link:
            linkDialog.open();
            break;
        case EditorActions.Action.Extract:
            extractDialog.open();
            break;
        default:
            controller.run(action);
            sourceText.forceActiveFocus();
        }
    }

    // EDIT-15: a picker whose pick replaces the text from `replaceStart` to
    // the cursor, and whose rows the text from `filterStart` to the cursor
    // filters.
    function openPicker(kind: int, replaceStart: int, filterStart: int) {
        pickerModel.kind = kind;
        pickerModel.filter = "";
        pickerModel.reload();
        picker.replaceStart = replaceStart;
        picker.filterStart = filterStart;
        pickerRows.currentIndex = 0;
        noteEditor.placePicker();
        picker.open();
        sourceText.forceActiveFocus();
    }

    // Under 600 px, above the toolbar at the full width. Else under the
    // cursor.
    function placePicker() {
        if (noteEditor.width < 600) {
            picker.x = 0;
            picker.width = noteEditor.width;
            picker.y = toolbar.y - picker.height;
            return;
        }
        const cursor = sourceText.cursorRectangle;
        const below = sourceText.mapToItem(noteEditor, cursor.x, cursor.y + cursor.height);
        picker.width = Math.min(360, noteEditor.width);
        picker.x = Math.max(0, Math.min(below.x, noteEditor.width - picker.width));
        picker.y = below.y;
    }

    // The typed text filters the picker. A move of the cursor out of it, or to
    // another line, closes the picker.
    function followPicker() {
        if (!picker.opened)
            return;
        const cursor = sourceText.cursorPosition;
        const typed = cursor >= picker.filterStart ? sourceText.getText(picker.filterStart, cursor) : "\n";
        if (/[\n\u2029]/.test(typed)) {
            picker.close();
            return;
        }
        pickerModel.filter = typed;
        pickerRows.currentIndex = 0;
        noteEditor.placePicker();
    }

    function takePick(row: int) {
        if (row >= 0 && row < pickerRows.count) {
            if (pickerModel.createsAt(row))
                controller.linkNewNote(picker.replaceStart, pickerModel.filter.trim());
            else
                controller.insertPick(picker.replaceStart, pickerModel.insertionAt(row));
        }
        picker.close();
    }

    // EDIT-13: opens the link of the source at (x, y) of the text.
    function openLinkAt(x: real, y: real) {
        const href = controller.linkAt(sourceText.positionAt(x, y));
        if (href !== "")
            router.activate(href);
    }

    function findNext(pattern: string, regex: bool, backward: bool) {
        controller.find(pattern, regex, backward);
    }

    function replace(pattern: string, replacement: string, regex: bool) {
        controller.replace(pattern, regex, replacement);
    }

    function replaceAll(pattern: string, replacement: string, regex: bool) {
        controller.replaceAll(pattern, regex, replacement);
    }

    // The first source line that shows.
    function topLine(): int {
        return controller.lineAt(sourceText.positionAt(0, flick.contentY));
    }

    // Puts `line` at the top of the editor.
    function showLine(line: int) {
        // The width of the text sets its wrapping, and an editor that just
        // showed gets its width at the next frame.
        column.ensurePolished();
        const top = sourceText.positionToRectangle(controller.positionOfLine(line)).y - sourceText.topPadding;
        flick.contentY = Math.max(0, Math.min(top, flick.contentHeight - flick.height));
    }

    objectName: "noteEditor"
    onActiveChanged: {
        if (!noteEditor.active)
            noteEditor.focusMode = false;
    }

    EditorController {
        id: controller

        session: noteEditor.session
        configuration: noteEditor.configuration
        editor: sourceText
        onFailed: message => noteEditor.failed(message)
        onNotified: message => noteEditor.notified(message)
        onTriggered: (kind, position) => noteEditor.openPicker(kind, position, position + 2)
    }

    LinkRouter {
        id: router

        session: noteEditor.session
        onFailed: message => noteEditor.failed(message)
    }

    EditorActions {
        id: actions
    }

    // KBD-01
    Instantiator {
        model: EditorActions {
            withShortcuts: true
        }

        delegate: Shortcut {
            required property int actionId
            required property var shortcut

            sequences: [shortcut]
            enabled: noteEditor.active
            onActivated: noteEditor.run(actionId)
        }
    }

    MarkdownHighlighter {
        textDocument: sourceText.textDocument
        coloring: noteEditor.configuration.coloring
        linkColor: noteEditor.maps.colors.colorLink
        strongColor: noteEditor.maps.colors.primary.colorPrimaryText
        emphasisColor: noteEditor.maps.colors.secondary.colorSecondaryText
        codeColor: noteEditor.maps.colors.border.colorFillTertiary
        secondaryColor: noteEditor.maps.colors.text.colorTextSecondary
        errorColor: noteEditor.maps.colors.status.colorError
        markColor: noteEditor.maps.colors.status.colorWarning
    }

    ColumnLayout {
        id: column

        anchors.fill: parent
        spacing: 0

        // NOTE-20
        Rectangle {
            objectName: "conflictBanner"
            visible: controller.state === DocumentSaver.State.Conflict
            color: noteEditor.maps.colors.status.colorWarningBg
            implicitHeight: conflictRow.implicitHeight + 2 * noteEditor.maps.spacing.padding.paddingSM
            Layout.fillWidth: true

            RowLayout {
                id: conflictRow

                anchors.fill: parent
                anchors.margins: noteEditor.maps.spacing.padding.paddingSM
                spacing: noteEditor.maps.spacing.margin.marginSM

                ColumnLayout {
                    spacing: noteEditor.maps.spacing.margin.marginXXS
                    Layout.fillWidth: true

                    Label {
                        text: qsTr("Saved as a conflict copy")
                        font.bold: true
                        Layout.fillWidth: true
                    }

                    Label {
                        variant: Label.BodySmall
                        text: qsTr("Another app changed this note. Your text is in the file %1.").arg(controller.conflictCopy)
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }

                Button {
                    objectName: "openCopyButton"
                    text: qsTr("Open copy")
                    onClicked: controller.openCopy()
                }
            }
        }

        Label {
            objectName: "editorNotice"
            visible: controller.notice !== ""
            variant: Label.BodySmall
            text: controller.notice
            wrapMode: Text.Wrap
            color: noteEditor.maps.colors.text.colorTextSecondary
            leftPadding: noteEditor.margin
            rightPadding: noteEditor.margin
            topPadding: noteEditor.maps.spacing.padding.paddingSM
            Layout.fillWidth: true
        }

        Flickable {
            id: flick

            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Layout.fillWidth: true
            Layout.fillHeight: true

            TextArea.flickable: TextArea {
                id: sourceText

                objectName: "editorText"
                textFormat: TextEdit.PlainText
                wrapMode: noteEditor.configuration.lineWrap ? TextEdit.Wrap : TextEdit.NoWrap
                readOnly: controller.readOnly
                selectByMouse: true
                persistentSelection: true
                font.family: controller.font.family
                leftPadding: noteEditor.sideMargin
                rightPadding: noteEditor.sideMargin
                topPadding: noteEditor.margin
                bottomPadding: noteEditor.margin
                background: null
                onCursorPositionChanged: noteEditor.followPicker()
                Keys.onReturnPressed: event => {
                    if (picker.opened)
                        noteEditor.takePick(pickerRows.currentIndex);
                    else
                        event.accepted = event.modifiers === Qt.NoModifier && controller.continueList();
                }
                Keys.onEnterPressed: event => {
                    if (picker.opened)
                        noteEditor.takePick(pickerRows.currentIndex);
                    else
                        event.accepted = event.modifiers === Qt.KeypadModifier && controller.continueList();
                }
                Keys.onUpPressed: event => {
                    if (picker.opened)
                        pickerRows.decrementCurrentIndex();
                    else
                        event.accepted = false;
                }
                Keys.onDownPressed: event => {
                    if (picker.opened)
                        pickerRows.incrementCurrentIndex();
                    else
                        event.accepted = false;
                }
                Keys.onTabPressed: noteEditor.run(EditorActions.Action.Indent)
                Keys.onBacktabPressed: noteEditor.run(EditorActions.Action.Outdent)
                Keys.onEscapePressed: event => {
                    if (picker.opened)
                        picker.close();
                    else if (noteEditor.focusMode)
                        noteEditor.focusMode = false;
                    else
                        event.accepted = false;
                }

                // EDIT-13: a Command-click or a long-press opens a link.
                TapHandler {
                    acceptedModifiers: Qt.ControlModifier
                    onTapped: eventPoint => noteEditor.openLinkAt(eventPoint.position.x, eventPoint.position.y)
                }

                TapHandler {
                    id: hold

                    acceptedButtons: Qt.LeftButton
                    onLongPressed: noteEditor.openLinkAt(hold.point.position.x, hold.point.position.y)
                }

                // EDIT-11
                T.ContextMenu.menu: Menu {
                    objectName: "selectionMenu"

                    ActionItem {
                        actionId: EditorActions.Action.Bold
                    }

                    ActionItem {
                        actionId: EditorActions.Action.Italic
                    }

                    ActionItem {
                        actionId: EditorActions.Action.Underline
                    }

                    ActionItem {
                        actionId: EditorActions.Action.Highlight
                    }

                    MenuSeparator {}

                    ActionItem {
                        actionId: EditorActions.Action.Undo
                        enabled: sourceText.canUndo && !controller.readOnly
                    }

                    ActionItem {
                        actionId: EditorActions.Action.Redo
                        enabled: sourceText.canRedo && !controller.readOnly
                    }

                    MenuSeparator {}

                    ActionItem {
                        actionId: EditorActions.Action.Cut
                        enabled: sourceText.selectionStart !== sourceText.selectionEnd && !controller.readOnly
                    }

                    ActionItem {
                        actionId: EditorActions.Action.Copy
                        enabled: sourceText.selectionStart !== sourceText.selectionEnd
                    }

                    ActionItem {
                        actionId: EditorActions.Action.Paste
                        enabled: sourceText.canPaste && !controller.readOnly
                    }

                    ActionItem {
                        actionId: EditorActions.Action.SelectAll
                        enabled: true
                    }
                }
            }

            ScrollBar.vertical: ScrollBar {}
            ScrollBar.horizontal: ScrollBar {}
        }

        EditorToolbar {
            id: toolbar

            canUndo: sourceText.canUndo
            canRedo: sourceText.canRedo
            readOnly: controller.readOnly
            locked: controller.locked
            focusMode: noteEditor.focusMode
            Layout.fillWidth: true
            onTriggered: action => noteEditor.run(action)
        }
    }

    Popup {
        id: picker

        property int replaceStart
        property int filterStart

        objectName: "picker"
        padding: 0
        closePolicy: Popup.CloseOnPressOutside

        ListView {
            id: pickerRows

            objectName: "pickerRows"
            implicitWidth: picker.width
            implicitHeight: Math.min(pickerRows.contentHeight, 6 * 48)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: PickerModel {
                id: pickerModel

                workspace: noteEditor.workspace
                configuration: noteEditor.configuration
                onFailed: message => noteEditor.failed(message)
            }
            delegate: ItemDelegate {
                id: pickerRow

                required property int index
                required property string label
                required property string detail

                objectName: "pickerRow"
                width: pickerRows.width
                highlighted: pickerRow.ListView.isCurrentItem
                onClicked: noteEditor.takePick(pickerRow.index)

                contentItem: ColumnLayout {
                    spacing: 0

                    Label {
                        text: pickerRow.label
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Label {
                        visible: pickerRow.detail !== ""
                        variant: Label.BodySmall
                        text: pickerRow.detail
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        color: noteEditor.maps.colors.text.colorTextSecondary
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }

    // LINK-15
    AdaptiveDialog {
        id: extractDialog

        objectName: "extractDialog"
        title: qsTr("Extract to a new note")
        acceptText: qsTr("Extract")
        acceptEnabled: extractTitle.text.trim() !== ""
        onOpenedChanged: {
            if (extractDialog.opened) {
                extractTitle.clear();
                extractTitle.forceActiveFocus();
            }
        }
        onAccepted: controller.extract(extractTitle.text.trim())

        TextField {
            id: extractTitle

            objectName: "extractTitle"
            placeholderText: qsTr("Title of the new note")
            Layout.fillWidth: true
            onAccepted: extractDialog.accept()
        }
    }

    AdaptiveDialog {
        id: linkDialog

        objectName: "linkDialog"
        title: qsTr("Link")
        acceptText: qsTr("Insert")
        acceptEnabled: linkTarget.text.trim() !== ""
        onOpenedChanged: {
            if (linkDialog.opened) {
                linkText.text = sourceText.selectedText;
                linkTarget.clear();
                linkTarget.forceActiveFocus();
            }
        }
        onAccepted: controller.insertLink(linkText.text, linkTarget.text.trim())

        TextField {
            id: linkText

            placeholderText: qsTr("Text")
            Layout.fillWidth: true
        }

        TextField {
            id: linkTarget

            placeholderText: qsTr("Target: a note, a file or an address")
            Layout.fillWidth: true
            onAccepted: linkDialog.accept()
        }
    }

    component ActionItem: MenuItem {
        id: item

        required property int actionId

        text: actions.nameOf(item.actionId)
        enabled: !controller.readOnly
        onTriggered: noteEditor.run(item.actionId)
    }
}
