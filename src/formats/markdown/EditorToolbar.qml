pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// TB-01: the actions of edit mode, in a row that scrolls sideways. A group is
// one button that opens a grid of its members.
ToolBar {
    id: toolbar

    required property bool canUndo
    required property bool canRedo
    required property bool readOnly
    required property bool locked
    required property bool focusMode
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal triggered(action: int)

    // A read-only text keeps the actions that change no text.
    function isEnabled(action: int): bool {
        switch (action) {
        case EditorActions.Action.Undo:
            return toolbar.canUndo && !toolbar.readOnly;
        case EditorActions.Action.Redo:
            return toolbar.canRedo && !toolbar.readOnly;
        case EditorActions.Action.Clipboard:
        case EditorActions.Action.Copy:
        case EditorActions.Action.SelectAll:
        case EditorActions.Action.Lock:
        case EditorActions.Action.FocusMode:
            return true;
        default:
            return !toolbar.readOnly;
        }
    }

    function isChecked(action: int): bool {
        return (action === EditorActions.Action.Lock && toolbar.locked) || (action === EditorActions.Action.FocusMode && toolbar.focusMode);
    }

    objectName: "editorToolbar"
    contentHeight: buttons.contentItem.childrenRect.height

    ListView {
        id: buttons

        anchors.fill: parent
        orientation: ListView.Horizontal
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        spacing: toolbar.maps.spacing.margin.marginXXS
        model: EditorActions {}
        delegate: ActionButton {
            id: button

            objectName: "toolbarButton"
            onClicked: {
                if (button.isGroup)
                    grid.openGroup(button.actionId, button.columns, button.x - buttons.contentX);
                else
                    toolbar.triggered(button.actionId);
            }
        }
    }

    Popup {
        id: grid

        property int group: EditorActions.Action.Headings
        property int columns: 1
        property real buttonX

        function openGroup(group: int, columns: int, buttonX: real) {
            grid.group = group;
            grid.columns = columns;
            grid.buttonX = buttonX;
            grid.open();
        }

        objectName: "actionGrid"
        x: Math.max(0, Math.min(grid.buttonX, toolbar.width - grid.width))
        y: -grid.height - toolbar.maps.spacing.margin.marginXXS

        GridLayout {
            columns: grid.columns
            columnSpacing: toolbar.maps.spacing.margin.marginXXS
            rowSpacing: toolbar.maps.spacing.margin.marginXXS

            Repeater {
                model: EditorActions {
                    group: grid.group
                }

                ActionButton {
                    id: member

                    objectName: "groupMember"
                    onClicked: {
                        grid.close();
                        toolbar.triggered(member.actionId);
                    }
                }
            }
        }
    }

    // TB-01: a hover or a long-press shows the name.
    component ActionButton: ToolButton {
        id: actionButton

        required property int actionId
        required property string name
        required property string iconSource
        required property string shortcutText
        required property bool isGroup
        required property int columns
        property bool held: false

        display: AbstractButton.IconOnly
        text: actionButton.name
        icon.source: actionButton.iconSource
        enabled: toolbar.isEnabled(actionButton.actionId)
        checked: toolbar.isChecked(actionButton.actionId)
        ToolTip.text: actionButton.shortcutText === "" ? actionButton.name : qsTr("%1 (%2)").arg(actionButton.name).arg(actionButton.shortcutText)
        ToolTip.visible: actionButton.hovered || actionButton.held
        onPressAndHold: actionButton.held = true
        onReleased: actionButton.held = false
        onCanceled: actionButton.held = false
    }
}
